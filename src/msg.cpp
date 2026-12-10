#include "msg.h"
#include <zmq.h>

void msg_init(Message *msg, int request_id, int type, int command) {
    msg->request_id = request_id;
    msg->type = type;
    msg->command = command;
    msg->status = MSG_STATUS_OK;
    msg->value = 0;
    msg->name.clear();
}

int msg_send_dealer(void *socket, const Message *msg) {
    MessageHeader header = {
        msg->request_id,
        msg->type,
        msg->command,
        msg->status,
        msg->value
    };

    std::string packet(sizeof(header), '\0');
    memcpy(&packet[0], &header, sizeof(header));
    packet += msg->name;

    return zmq_send(socket, packet.data(), packet.size(), 0) < 0 ? -1 : 0;
}

int msg_recv_dealer(void *socket, Message *msg) {
    zmq_msg_t frame;
    zmq_msg_init(&frame);

    if (zmq_msg_recv(&frame, socket, 0) < 0) {
        zmq_msg_close(&frame);
        return -1;
    }

    size_t size = zmq_msg_size(&frame);

    if (size < sizeof(MessageHeader)) {
        zmq_msg_close(&frame);
        return -1;
    }

    MessageHeader header;
    const char *data = (const char *)zmq_msg_data(&frame);

    memcpy(&header, data, sizeof(header));

    msg->request_id = header.request_id;
    msg->type = header.type;
    msg->command = header.command;
    msg->status = header.status;
    msg->value = header.value;

    msg->name.assign(data + sizeof(header), size - sizeof(header));

    zmq_msg_close(&frame);

    return 0;
}

int msg_send_router(void *socket, const std::string &identity, const Message *msg) {
    if (zmq_send(socket, identity.data(), identity.size(), ZMQ_SNDMORE) < 0)
        return -1;
    return msg_send_dealer(socket, msg);
}

int msg_recv_router(void *socket, std::string &identity, Message *msg) {
    zmq_msg_t frame;
    zmq_msg_init(&frame);

    if (zmq_msg_recv(&frame, socket, 0) < 0) {
        zmq_msg_close(&frame);
        return -1;
    }

    identity.assign((const char *)zmq_msg_data(&frame), zmq_msg_size(&frame));

    zmq_msg_close(&frame);

    return msg_recv_dealer(socket, msg);
}
