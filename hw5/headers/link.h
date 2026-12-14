#ifndef LINK_H
#define LINK_H

#include "net.h"


/* Один участник производства со стороны сервера */
typedef struct {
    Peer peer;
    int online;
    long long last_seen; /* когда последний раз получали от него сообщение */

    long long job_seq; /* номер выданного задания, 0 - задания нет */
    long job_ms; /* длительность задания */
    int job_item; /* номер детали или изделия */
} Slot;

/* Связь с участниками по UDP */
typedef struct {
    int fd; /* общий сокет сервера */
    long long next_seq; /* номер следующего задания */
    Slot slots[MAX_WORKERS];
} Link;


int link_start(Link *link, const char *ip, const char *port);
void link_send_job(Link *link, int worker_id, int item, long duration_ms);
int link_wait_done(Link *link, int timeout_ms, int *worker_id, int *verdict);
int link_online(const Link *link);
void link_stop(Link *link);

#endif
