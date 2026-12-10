#include "msg.h"

#include <zmq.h>
#include <string.h>


void msg_init(Message *msg,int request_id,int type,int command) {
    msg->request_id = request_id;
    msg->type = type;
    msg->command = command;
    msg->status = MSG_STATUS_OK;
    msg->value = 0;
    msg->name.clear();
}

int msg_has_more(void *socket) {
    int more = 0;
    size_t size = sizeof(more);

    if (zmq_getsockopt(socket,ZMQ_RCVMORE,&more,&size) != 0) {
        return -1;
    }

    return more;
}

void msg_discard_remaining(void *socket) {
    int more = msg_has_more(socket);

    while (more == 1) {
        zmq_msg_t frame;

        if (zmq_msg_init(&frame) != 0) {
            return;
        }

        if (zmq_msg_recv(&frame, socket, 0) < 0) {
            zmq_msg_close(&frame);
            return;
        }

        zmq_msg_close(&frame);

        more = msg_has_more(socket);
    }
}

int msg_send_frame(void *socket,const void *data,size_t size,int flags) {
    int result = zmq_send(socket, data, size, flags);

    if (result < 0 || (size_t) result != size) {
        return -1;
    }

    return 0;
}

int msg_recv_frame(void *socket,zmq_msg_t *frame) {
    if (zmq_msg_init(frame) != 0) {
        return -1;
    }

    if (zmq_msg_recv(frame, socket, 0) < 0) {
        zmq_msg_close(frame);
        return -1;
    }

    return 0;
}

void msg_make_header(const Message *msg,MessageHeader *header) {
    header->request_id = msg->request_id;
    header->type = msg->type;
    header->command = msg->command;
    header->status = msg->status;
    header->value = msg->value;
}

void msg_read_header(Message *msg,const MessageHeader *header) {
    msg->request_id = header->request_id;
    msg->type = header->type;
    msg->command = header->command;
    msg->status = header->status;
    msg->value = header->value;
}


int msg_send_body(void *socket,const Message *msg) {
    MessageHeader header;

    msg_make_header(msg, &header);

    if (msg_send_frame(socket,&header,sizeof(header),ZMQ_SNDMORE) != 0) {
        return -1;
    }

    return msg_send_frame(socket,msg->name.data(),msg->name.size(),0);
}

int msg_recv_body(void *socket,Message *msg) {
    zmq_msg_t frame;

    MessageHeader header;

    if (msg_recv_frame(socket, &frame) != 0) {
        return -1;
    }

    size_t header_size = zmq_msg_size(&frame);
    int more = msg_has_more(socket);

    if (header_size != sizeof(header) || more != 1) {
        zmq_msg_close(&frame);

        if (more == 1) {
            msg_discard_remaining(socket);
        }

        return -1;
    }

    memcpy(&header, zmq_msg_data(&frame), sizeof(header));

    zmq_msg_close(&frame);

    if (msg_recv_frame(socket, &frame) != 0) {
        return -1;
    }

    size_t name_size = zmq_msg_size(&frame);
    more = msg_has_more(socket);

    if (more != 0) {
        zmq_msg_close(&frame);

        if (more == 1) {
            msg_discard_remaining(socket);
        }

        return -1;
    }

    if (name_size == 0) {
        msg->name.clear();
    } else {
        msg->name.assign(
            (const char *) zmq_msg_data(&frame),
            name_size
        );
    }

    zmq_msg_close(&frame);

    msg_read_header(msg, &header);

    return 0;
}

int msg_send_dealer(void *socket, const Message *msg) {
    return msg_send_body(socket, msg);
}

int msg_recv_dealer(void *socket, Message *msg) {
    return msg_recv_body(socket, msg);
}

int msg_send_router(void *socket,const std::string &identity,const Message *msg) {
    if (identity.empty()) {
        return -1;
    }

    if (msg_send_frame(socket,identity.data(),identity.size(),ZMQ_SNDMORE) != 0) {
        return -1;
    }

    return msg_send_body(socket, msg);
}

int msg_recv_router(void *socket,std::string &identity,Message *msg) {
    zmq_msg_t frame;

    if (msg_recv_frame(socket, &frame) != 0) {
        return -1;
    }

    size_t identity_size = zmq_msg_size(&frame);

    if (identity_size == 0) {
        int more = msg_has_more(socket);
        zmq_msg_close(&frame);

        if (more == 1) {
            msg_discard_remaining(socket);
        }

        return -1;
    }

    identity.assign((const char *) zmq_msg_data(&frame),identity_size);

    int more = msg_has_more(socket);

    zmq_msg_close(&frame);

    if (more != 1) {
        return -1;
    }

    return msg_recv_body(socket, msg);
}
