#include "controller.h"
#include <zmq.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <sys/wait.h>

long long controller_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

std::string controller_identity(int id) {
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%d", id);
    return "node_" + std::string(buffer);
}

int controller_next_request_id(Controller *c) {
    int id = c->next_request_id;

    while (id <= 0 || c->pending.find(id) != c->pending.end() || c->responses.find(id) != c->responses.end()) {
        id = (id == INT_MAX) ? 1 : id + 1;
    }

    c->next_request_id = (id == INT_MAX) ? 1 : id + 1;
    return id;
}

int controller_receive(Controller *c, std::string &identity, Message *message, int timeout_ms) {
    zmq_pollitem_t item = {c->socket, 0, ZMQ_POLLIN, 0};

    int result;
    do {
        result = zmq_poll(&item, 1, timeout_ms);
    }
    while (result < 0 && errno == EINTR);

    if (result <= 0)
        return result;
    return msg_recv_router(c->socket, identity, message) == 0 ? 1 : CONTROLLER_ERROR;
}

int controller_store_response(Controller *c, const std::string &identity, const Message *message) {
    if (message->type != MSG_TYPE_RESPONSE)
        return 0;

    std::map<int, PendingRequest>::iterator p = c->pending.find(message->request_id);
    if (p == c->pending.end())
        return 0;

    WorkerNode *node = worker_list_find(&c->workers, p->second.node_id);

    if (node == NULL || controller_identity(node->id) != identity || p->second.command != message->command)
        return 0;

    c->responses[message->request_id] = *message;
    return 1;
}

int controller_wait_ready(Controller *c, const std::string &identity, int timeout_ms) {
    long long deadline = controller_now_ms() + timeout_ms;

    while (controller_now_ms() < deadline) {
        std::string received_identity;
        Message message;

        int result = controller_receive(c, received_identity, &message, (int)(deadline - controller_now_ms()));

        if (result < 0)
            return CONTROLLER_ERROR;
        if (result == 0)
            break;

        if (received_identity == identity && message.type == MSG_TYPE_RESPONSE && message.command == MSG_CMD_READY && message.status == MSG_STATUS_OK) {
            return CONTROLLER_OK;
        }

        controller_store_response(c, received_identity, &message);
    }

    return CONTROLLER_UNAVAILABLE;
}

int controller_send(Controller *c, int node_id, int command, const std::string &name, int value, int *request_id) {
    WorkerNode *node = worker_list_find(&c->workers, node_id);
    if (node == NULL)
        return CONTROLLER_NOT_FOUND;

    int id = controller_next_request_id(c);

    Message message;
    msg_init(&message, id, MSG_TYPE_REQUEST, command);
    message.name = name;
    message.value = value;

    PendingRequest p = {node_id, command};
    c->pending[id] = p;

    if (msg_send_router(c->socket, controller_identity(node_id), &message) != 0) {
        c->pending.erase(id);
        node->available = 0;
        return CONTROLLER_UNAVAILABLE;
    }

    *request_id = id;
    return CONTROLLER_OK;
}

int controller_send_exec(Controller *c, int node_id, const std::string &name, int has_value, int value, int *request_id) {
    WorkerNode *node = worker_list_find(&c->workers, node_id);

    if (node == NULL)
        return CONTROLLER_NOT_FOUND;
    if (!node->available)
        return CONTROLLER_UNAVAILABLE;

    return controller_send(c, node_id, has_value ? MSG_CMD_SET : MSG_CMD_GET, name, value, request_id);
}

int controller_wait_response(Controller *c, int node_id, int request_id, Message *response, int timeout_ms) {
    long long deadline = controller_now_ms() + timeout_ms;

    while (c->responses.find(request_id) == c->responses.end()) {
        int remaining = (int)(deadline - controller_now_ms());
        if (remaining <= 0) break;

        std::string identity;
        Message message;

        int result = controller_receive(c, identity, &message, remaining);
        if (result <= 0)
            break;

        controller_store_response(c, identity, &message);
    }

    std::map<int, Message>::iterator r = c->responses.find(request_id);

    if (r == c->responses.end()) {
        c->pending.erase(request_id);

        WorkerNode *node = worker_list_find(&c->workers, node_id);
        if (node != NULL) node->available = 0;

        return CONTROLLER_UNAVAILABLE;
    }

    *response = r->second;
    c->responses.erase(r);
    c->pending.erase(request_id);

    WorkerNode *node = worker_list_find(&c->workers, node_id);
    if (node != NULL)
        node->available = 1;

    return CONTROLLER_OK;
}

int controller_poll_response(Controller *c, int *node_id, int *request_id, Message *response, int timeout_ms) {
    if (c->responses.empty()) {
        std::string identity;
        Message message;

        int result = controller_receive(c, identity, &message, timeout_ms);
        if (result <= 0)
            return result;

        controller_store_response(c, identity, &message);
    }

    if (c->responses.empty())
        return 0;

    std::map<int, Message>::iterator r = c->responses.begin();
    std::map<int, PendingRequest>::iterator p = c->pending.find(r->first);

    if (p == c->pending.end()) {
        c->responses.erase(r);
        return 0;
    }

    *node_id = p->second.node_id;
    *request_id = r->first;
    *response = r->second;

    WorkerNode *node = worker_list_find(&c->workers, *node_id);
    if (node != NULL)
        node->available = 1;

    c->pending.erase(p);
    c->responses.erase(r);

    return 1;
}

int controller_create_node(Controller *c, int id, pid_t *created_pid) {
    if (worker_list_find(&c->workers, id) != NULL)
        return CONTROLLER_ALREADY_EXISTS;

    pid_t pid = fork();

    if (pid == 0) {
        char buffer[32];
        snprintf(buffer, sizeof(buffer), "%d", id);
        execlp(c->executable_path.c_str(), c->executable_path.c_str(), "worker", buffer, c->endpoint.c_str(), (char *)NULL);
        _exit(1);
    }

    if (pid < 0)
        return CONTROLLER_ERROR;

    if (controller_wait_ready(c, controller_identity(id), 5000) != CONTROLLER_OK) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return CONTROLLER_UNAVAILABLE;
    }

    if (worker_list_add(&c->workers, id, pid) != 0) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return CONTROLLER_ERROR;
    }

    if (created_pid != NULL) *created_pid = pid;

    return CONTROLLER_OK;
}

int controller_remove_node(Controller *c, int id) {
    WorkerNode *node = worker_list_find(&c->workers, id);
    if (node == NULL)
        return CONTROLLER_NOT_FOUND;

    pid_t pid = node->pid;
    int request_id;
    Message response;

    int result = controller_send(c, id, MSG_CMD_STOP, "", 0, &request_id);

    if (result == CONTROLLER_OK) {
        result = controller_wait_response(c, id, request_id, &response, REQUEST_TIMEOUT);
    }

    int success = result == CONTROLLER_OK && response.status == MSG_STATUS_OK;

    if (!success)
        kill(pid, SIGKILL);

    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}

    std::map<int, PendingRequest>::iterator p = c->pending.begin();

    while (p != c->pending.end()) {
        if (p->second.node_id == id) {
            c->responses.erase(p->first);
            p = c->pending.erase(p);
        } else {
            ++p;
        }
    }

    worker_list_remove(&c->workers, id);

    return success ? CONTROLLER_OK : CONTROLLER_UNAVAILABLE;
}

int controller_ping_all(Controller *c, std::string &unavailable_ids) {
    std::map<int, int> requests;
    WorkerNode *node;

    for (node = c->workers.manager.next; node != NULL; node = node->next) {
        node->available = 0;

        int request_id;
        if (controller_send(c, node->id, MSG_CMD_PING, "", 0, &request_id) == CONTROLLER_OK) {
            requests[request_id] = node->id;
        }
    }

    long long deadline = controller_now_ms() + PING_TIMEOUT;

    while (1) {
        int done = 1;

        std::map<int, int>::iterator r;
        for (r = requests.begin(); r != requests.end(); ++r) {
            if (c->responses.find(r->first) == c->responses.end()) {
                done = 0;
                break;
            }
        }

        if (done || controller_now_ms() >= deadline)
            break;

        std::string identity;
        Message message;

        int result = controller_receive(c, identity, &message, (int)(deadline - controller_now_ms()));
        if (result <= 0)
            break;

        controller_store_response(c, identity, &message);
    }

    std::map<int, int>::iterator r;

    for (r = requests.begin(); r != requests.end(); ++r) {
        node = worker_list_find(&c->workers, r->second);

        std::map<int, Message>::iterator response = c->responses.find(r->first);

        if (node != NULL && response != c->responses.end() && response->second.status == MSG_STATUS_OK) {
            node->available = 1;
        }

        c->pending.erase(r->first);
        c->responses.erase(r->first);
    }

    unavailable_ids.clear();

    for (node = c->workers.manager.next; node != NULL; node = node->next) {
        if (!node->available) {
            char buffer[32];
            snprintf(buffer, sizeof(buffer), "%d", node->id);

            if (!unavailable_ids.empty()) unavailable_ids += ";";
            unavailable_ids += buffer;
        }
    }

    if (unavailable_ids.empty()) unavailable_ids = "-1";

    return CONTROLLER_OK;
}

int controller_init(Controller *c, const std::string &endpoint, const std::string &executable_path) {
    c->context = NULL;
    c->socket = NULL;

    worker_list_init(&c->workers, getpid());

    c->pending.clear();
    c->responses.clear();
    c->next_request_id = 1;

    c->endpoint = endpoint;
    c->executable_path = executable_path;

    c->context = zmq_ctx_new();
    if (c->context == NULL)
        return CONTROLLER_ERROR;

    c->socket = zmq_socket(c->context, ZMQ_ROUTER);
    if (c->socket == NULL)
        return CONTROLLER_ERROR;

    int linger = 0;
    int mandatory = 1;

    zmq_setsockopt(c->socket, ZMQ_LINGER, &linger, sizeof(linger));
    zmq_setsockopt(c->socket, ZMQ_ROUTER_MANDATORY, &mandatory, sizeof(mandatory));

    if (zmq_bind(c->socket, c->endpoint.c_str()) != 0)
        return CONTROLLER_ERROR;

    return CONTROLLER_OK;
}

void controller_destroy(Controller *c) {
    WorkerNode *node = c->workers.manager.next;

    while (node != NULL) {
        kill(node->pid, SIGKILL);
        while (waitpid(node->pid, NULL, 0) < 0 && errno == EINTR) {}
        node = node->next;
    }

    worker_list_clear(&c->workers);

    c->pending.clear();
    c->responses.clear();

    if (c->socket != NULL)
        zmq_close(c->socket);
    if (c->context != NULL)
        zmq_ctx_term(c->context);
}