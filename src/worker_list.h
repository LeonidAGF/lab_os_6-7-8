#pragma once
#include <sys/types.h>

typedef struct WorkerNode {
    int id;
    pid_t pid;
    int available;
    struct WorkerNode *next;
} WorkerNode;

typedef struct {
    WorkerNode manager;
} WorkerList;

void worker_list_init(WorkerList *list, pid_t manager_pid);
WorkerNode *worker_list_find(WorkerList *list, int id);
int worker_list_add(WorkerList *list, int id, pid_t pid);
int worker_list_remove(WorkerList *list, int id);
void worker_list_clear(WorkerList *list);
