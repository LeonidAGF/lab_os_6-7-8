#include "node.h"
#include <zmq.h>
#include <stdio.h>

int node_init(Node *node, int id, const std::string &endpoint) {

    node->id = id;
    node->endpoint = endpoint;
    node->dictionary.clear();
    node->running = 1;
    node->context = NULL;
    node->socket = NULL;

    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%d", id);
    node->identity = "node_" + std::string(buffer);

    node->context = zmq_ctx_new();
    node->socket = zmq_socket(node->context, ZMQ_DEALER);

    int linger = 0;
    zmq_setsockopt(node->socket, ZMQ_LINGER, &linger, sizeof(linger));
    zmq_setsockopt(node->socket, ZMQ_ROUTING_ID, node->identity.data(), node->identity.size());

    if (zmq_connect(node->socket, endpoint.c_str()) != 0) {
        return NODE_ERROR;
    }

    return NODE_OK;
}

int node_run(Node *node) {
    Message ready;
    msg_init(&ready, 0, MSG_TYPE_RESPONSE, MSG_CMD_READY);

    if (msg_send_dealer(node->socket, &ready) != 0)
        return NODE_ERROR;

    while (node->running) {
        Message request;
        if (msg_recv_dealer(node->socket, &request) != 0)
            return NODE_ERROR;

        Message response;
        msg_init(&response, request.request_id, MSG_TYPE_RESPONSE, request.command);

        if (request.command == MSG_CMD_SET) {
            node->dictionary[request.name] = request.value;
        }

        else if (request.command == MSG_CMD_GET) {
            std::map<std::string, int>::iterator it = node->dictionary.find(request.name);

            if (it == node->dictionary.end()) {
                response.status = MSG_STATUS_NOT_FOUND;
            } else {
                response.value = it->second;
            }

            response.name = request.name;
        }

        else if (request.command == MSG_CMD_PING) {
            response.status = MSG_STATUS_OK;
        }

        else if (request.command == MSG_CMD_STOP) {
            node->running = 0;
        }

        else {
            response.status = MSG_STATUS_ERROR;
        }

        if (msg_send_dealer(node->socket, &response) != 0)
            return NODE_ERROR;
    }

    return NODE_OK;
}

void node_destroy(Node *node) {
    if (node->socket != NULL)
        zmq_close(node->socket);
    if (node->context != NULL)
        zmq_ctx_term(node->context);

    node->dictionary.clear();
}