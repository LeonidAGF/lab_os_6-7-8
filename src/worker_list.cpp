#include "worker_list.h"
#include <stdlib.h>

void worker_list_init(WorkerList *list, pid_t manager_pid) {
    list->manager.id = -1;
    list->manager.pid = manager_pid;
    list->manager.available = 1;
    list->manager.next = NULL;
}

WorkerNode *worker_list_find(WorkerList *list, int id) {
    WorkerNode *current = list->manager.next;

    while (current != NULL) {
        if (current->id == id)
            return current;
        current = current->next;
    }

    return NULL;
}

int worker_list_add(WorkerList *list, int id, pid_t pid) {
    if (worker_list_find(list, id) != NULL)
        return -1;

    WorkerNode *node = (WorkerNode *)malloc(sizeof(WorkerNode));
    if (node == NULL)
        return -1;

    node->id = id;
    node->pid = pid;
    node->available = 1;
    node->next = NULL;

    WorkerNode *current = &list->manager;

    while (current->next != NULL)
        current = current->next;

    current->next = node;

    return 0;
}

int worker_list_remove(WorkerList *list, int id) {
    WorkerNode *previous = &list->manager;

    while (previous->next != NULL && previous->next->id != id) {
        previous = previous->next;
    }

    if (previous->next == NULL)
        return -1;

    WorkerNode *node = previous->next;
    previous->next = node->next;

    free(node);

    return 0;
}

void worker_list_clear(WorkerList *list) {
    WorkerNode *current = list->manager.next;

    while (current != NULL) {
        WorkerNode *next = current->next;
        free(current);
        current = next;
    }

    list->manager.next = NULL;
}
