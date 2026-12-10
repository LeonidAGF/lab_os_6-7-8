#pragma once

#include <map>
#include <string>

#include "msg.h"
#include "worker_list.h"

#define PING_TIMEOUT 1000
#define REQUEST_TIMEOUT 3000

typedef struct {
    int node_id;
    int command;
} PendingRequest;

typedef struct {
    void *context;
    void *socket;

    WorkerList workers;

    std::map<int, PendingRequest> pending;
    std::map<int, Message> responses;

    int next_request_id;

    std::string endpoint;
    std::string executable_path;
} Controller;

enum ControllerResult {
    CONTROLLER_OK = 0,
    CONTROLLER_ERROR = -1,
    CONTROLLER_ALREADY_EXISTS = 1,
    CONTROLLER_NOT_FOUND = 2,
    CONTROLLER_UNAVAILABLE = 3
};

int controller_init(Controller *c, const std::string &endpoint, const std::string &executable_path);

void controller_destroy(Controller *c);

int controller_create_node(Controller *c, int id, pid_t *pid);

int controller_remove_node(Controller *c, int id);

int controller_send(Controller *c, int node_id, int command, const std::string &name, int value, int *request_id);

int controller_send_exec(Controller *c, int node_id, const std::string &name, int has_value, int value,
                         int *request_id);

int controller_wait_response(Controller *c, int node_id, int request_id, Message *response, int timeout_ms);

int controller_poll_response(Controller *c, int *node_id, int *request_id, Message *response, int timeout_ms);

int controller_ping_all(Controller *c, std::string &unavailable_ids);

int controller_receive(Controller *c, std::string &identity, Message *message, int timeout_ms);

int controller_store_response(Controller *c, const std::string &identity, const Message *message);

int controller_wait_ready(Controller *c, const std::string &identity, int timeout_ms);

int controller_next_request_id(Controller *c);

long long controller_now_ms(void);

std::string controller_identity(int id);
