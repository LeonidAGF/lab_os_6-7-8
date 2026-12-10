
#include "controller.h"
#include "node.h"

#include <zmq.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <map>

int main(int argc, char *argv[]) {
    std::string endpoint = "tcp://127.0.0.1:5555";

    if (argc == 4 && strcmp(argv[1], "worker") == 0) {
        char *end;
        int id = (int)strtol(argv[2], &end, 10);

        if (*end != '\0')
            return 1;

        Node node = {};

        if (node_init(&node, id, argv[3]) != NODE_OK) {
            node_destroy(&node);
            return 1;
        }

        int result = node_run(&node);
        node_destroy(&node);

        return result;
    }

    if (argc != 1)
        return 1;

    Controller controller;
    if (controller_init(&controller, endpoint, argv[0]) != CONTROLLER_OK) {
        printf("Error: Cannot initialize controller\n");
        return 1;
    }

    std::string input;
    std::map<int, int> requests;
    std::map<int, long long> request_times;

    int running = 1;
    int pr = 0;

    while (running) {

        if (!pr) {
            fflush(stdout);
            pr = 1;
        }

        zmq_pollitem_t items[2] = {
            {controller.socket, 0, ZMQ_POLLIN, 0},
            {NULL, STDIN_FILENO, ZMQ_POLLIN, 0}
        };

        int result = zmq_poll(items, 2, 100);

        if (result < 0 && errno == EINTR)
            continue;
        if (result < 0)
            break;

        while (1) {
            int node_id, request_id;
            Message response;

            int result = controller_poll_response(&controller, &node_id, &request_id, &response, 0);
            if (result <= 0) break;

            requests.erase(request_id);
            request_times.erase(request_id);

            printf("\n");

            if (response.command == MSG_CMD_SET && response.status == MSG_STATUS_OK) {
                printf("Ok:%d\n", node_id);
            } else if (response.command == MSG_CMD_GET && response.status == MSG_STATUS_OK) {
                printf("Ok:%d: %d\n", node_id, response.value);
            } else if (response.command == MSG_CMD_GET && response.status == MSG_STATUS_NOT_FOUND) {
                printf("Ok:%d: '%s' not found\n", node_id, response.name.c_str());
            } else {
                printf("Error:%d: Custom error\n", node_id);
            }

            printf("%s", input.c_str());
            fflush(stdout);
        }

        long long now = controller_now_ms();
        std::map<int, long long>::iterator it = request_times.begin();

        while (it != request_times.end()) {
            if (now - it->second >= REQUEST_TIMEOUT) {
                int request_id = it->first;
                int node_id = requests[request_id];
                Message response;

                int status = controller_wait_response(&controller, node_id, request_id, &response, 10);

                printf("\n");

                if (status == CONTROLLER_OK) {
                    if (response.command == MSG_CMD_SET && response.status == MSG_STATUS_OK) {
                        printf("Ok:%d\n", node_id);
                    } else if (response.command == MSG_CMD_GET && response.status == MSG_STATUS_OK) {
                        printf("Ok:%d: %d\n", node_id, response.value);
                    } else if (response.command == MSG_CMD_GET && response.status == MSG_STATUS_NOT_FOUND) {
                        printf("Ok:%d: '%s' not found\n", node_id, response.name.c_str());
                    } else {
                        printf("Error:%d: Custom error\n", node_id);
                    }
                } else {
                    printf("Error:%d: Node is unavailable\n", node_id);
                }

                requests.erase(request_id);
                it = request_times.erase(it);

                printf("%s", input.c_str());
                fflush(stdout);
            } else {
                ++it;
            }
        }

        if (items[1].revents & ZMQ_POLLIN) {
            char ch;

            if (read(STDIN_FILENO, &ch, 1) <= 0) {
                running = 0;
                break;
            }

            if (ch != '\n' && ch != '\r') {
                input += ch;
                continue;
            }

            if (!isatty(STDIN_FILENO)) 
                printf("\n");

            std::string line = input;
            input.clear();

            char *args[5];
            int count = 0;

            if (!line.empty()) {
                char *token = strtok(&line[0], " \t\r\n");

                while (token != NULL && count < 5) {
                    args[count++] = token;
                    token = strtok(NULL, " \t\r\n");
                }

                if (token != NULL) {
                    printf("Error: Invalid command\n");
                    pr = 0;
                    continue;
                }
            }

            if (count == 0) {
                pr = 0;
                continue;
            }

            if (strcmp(args[0], "create") == 0) {
                if (count != 2 && count != 3) {
                    printf("Error: Invalid command\n");
                } else {
                    char *end;
                    long id = strtol(args[1], &end, 10);

                    if (*end != '\0' || id < INT_MIN || id > INT_MAX) {
                        printf("Error: Invalid ID\n");
                    } else {
                        pid_t pid;
                        int status = controller_create_node(&controller, (int)id, &pid);

                        if (status == CONTROLLER_OK) {
                            printf("Ok: %ld\n", (long)pid);
                        } else if (status == CONTROLLER_ALREADY_EXISTS) {
                            printf("Error: Already exists\n");
                        } else {
                            printf("Error: Custom error\n");
                        }
                    }
                }
            }

            else if (strcmp(args[0], "remove") == 0) {
                if (count != 2) {
                    printf("Error: Invalid command\n");
                } else {
                    char *end;
                    long id = strtol(args[1], &end, 10);

                    if (*end != '\0' || id < INT_MIN || id > INT_MAX) {
                        printf("Error: Invalid ID\n");
                    } else {
                        int status = controller_remove_node(&controller, (int)id);

                        if (status == CONTROLLER_OK) {
                            printf("Ok\n");
                        } else if (status == CONTROLLER_NOT_FOUND) {
                            printf("Error: Not found\n");
                        } else {
                            printf("Error: Node is unavailable\n");
                        }
                    }
                }
            }

            else if (strcmp(args[0], "exec") == 0) {
                if (count != 3 && count != 4) {
                    printf("Error: Invalid command\n");
                } else {
                    char *end;
                    long id = strtol(args[1], &end, 10);

                    if (*end != '\0' || id < INT_MIN || id > INT_MAX) {
                        printf("Error: Invalid ID\n");
                    } else {
                        int valid_name = strlen(args[2]) > 0;

                        for (int i = 0; args[2][i] != '\0'; i++) {
                            char ch = args[2][i];

                            if (!((ch >= 'A' && ch <= 'Z') ||(ch >= 'a' && ch <= 'z') ||(ch >= '0' && ch <= '9'))) {
                                valid_name = 0;
                            }
                        }

                        int has_value = (count == 4);
                        int value = 0;

                        if (has_value) {
                            long parsed = strtol(args[3], &end, 10);

                            if (*end != '\0' || parsed < INT_MIN || parsed > INT_MAX) {
                                printf("Error: Invalid value\n");
                                pr = 0;
                                continue;
                            }

                            value = (int)parsed;
                        }

                        if (!valid_name) {
                            printf("Error: Invalid name\n");
                        } else {
                            int request_id;

                            int status = controller_send_exec(&controller, (int)id, args[2], has_value, value, &request_id);

                            if (status == CONTROLLER_NOT_FOUND) {
                                printf("Error:%ld: Not found\n", id);
                            } else if (status == CONTROLLER_UNAVAILABLE) {
                                printf("Error:%ld: Node is unavailable\n", id);
                            } else if (status != CONTROLLER_OK) {
                                printf("Error:%ld: Custom error\n", id);
                            } else {
                                requests[request_id] = (int)id;
                                request_times[request_id] = controller_now_ms();
                            }
                        }
                    }
                }
            }

            else if (strcmp(args[0], "pingall") == 0) {
                std::string unavailable_ids;

                if (count != 1) {
                    printf("Error: Invalid command\n");
                } else if (controller_ping_all(&controller, unavailable_ids) == CONTROLLER_OK) {
                    printf("Ok: %s\n", unavailable_ids.c_str());
                } else {
                    printf("Error: Custom error\n");
                }
            }

            else if (strcmp(args[0], "exit") == 0 && count == 1) {
                running = 0;
            }

            else {
                printf("Error: Unknown command\n");
            }

            pr = 0;
        }
    }

    controller_destroy(&controller);
    return 0;
}