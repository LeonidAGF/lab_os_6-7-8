#pragma once
#include <map>
#include <string>
#include "msg.h"

typedef struct {
    int id;
    void *context;
    void *socket;
    std::string endpoint;
    std::string identity;
    std::map<std::string, int> dictionary;
    int running;
} Node;

enum NodeResult {
    NODE_OK = 0,
    NODE_ERROR = -1
};

int node_init(Node *node, int id, const std::string &endpoint);
int node_run(Node *node);
void node_destroy(Node *node);