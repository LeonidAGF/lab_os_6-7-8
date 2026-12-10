#pragma once
#include <string>
#include <string.h>

enum MessageType {
    MSG_TYPE_REQUEST = 1,
    MSG_TYPE_RESPONSE = 2
};

enum MessageCommand {
    MSG_CMD_READY = 1,
    MSG_CMD_SET = 2,
    MSG_CMD_GET = 3,
    MSG_CMD_PING = 4,
    MSG_CMD_STOP = 5
};

enum MessageStatus {
    MSG_STATUS_OK = 0,
    MSG_STATUS_NOT_FOUND = 1,
    MSG_STATUS_ERROR = 2
};

typedef struct {
    int request_id;
    int type;
    int command;
    int status;
    int value;
    std::string name;
} Message;

typedef struct {
    int request_id;
    int type;
    int command;
    int status;
    int value;
} MessageHeader;

void msg_init(Message *msg, int request_id, int type, int command);

int msg_send_dealer(void *socket, const Message *msg);

int msg_recv_dealer(void *socket, Message *msg);

int msg_send_router(void *socket, const std::string &identity, const Message *msg);

int msg_recv_router(void *socket, std::string &identity, Message *msg);
