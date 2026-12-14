#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "link.h"
#include "observer.h"
#include "process.h"


/* Открыть сокет сервера */
int link_start(Link *link, const char *ip, const char *port)
{
    memset(link, 0, sizeof(*link));
    /* номера растут и между перезапусками сервера, участники не спутают новое задание со старым */
    link->next_seq = (long long)time(NULL) * 1000;
    link->fd = net_open_server(ip, port);

    return link->fd >= 0;
}

/* Отправить участнику его текущее задание */
static void send_job(Link *link, int worker_id)
{
    Slot *slot = &link->slots[worker_id];

    net_send_to(link->fd, &slot->peer, "JOB %lld %ld %d", slot->job_seq, slot->job_ms, slot->job_item);
    printf("send job to %s (item %d)\n", worker_name(worker_id), slot->job_item);
}

/* Пока кто-то отключён, новые задания не раздаются: линия ждёт, уже начатые работы доделываются.
   Иначе остальные забивают накопители и контроль блокируется */
static int line_ready(const Link *link)
{
    return link_online(link) == MAX_WORKERS;
}

/* Фабрика назначает участнику задание. Если линия стоит, он получит его позже, на свой HELLO */
void link_send_job(Link *link, int worker_id, int item, long duration_ms)
{
    if (worker_id < 0 || worker_id >= MAX_WORKERS) return;

    Slot *slot = &link->slots[worker_id];
    slot->job_seq = link->next_seq++;
    slot->job_ms = duration_ms;
    slot->job_item = item;

    if (line_ready(link)) send_job(link, worker_id);
}

/* Участник отключился: сам сообщил об этом или долго молчит */
static void set_offline(Link *link, int worker_id)
{
    link->slots[worker_id].online = 0;

    printf("%s disconnected\n", worker_name(worker_id));
    event_log("%s disconnected", worker_name(worker_id));

    if (link_online(link) == MAX_WORKERS - 1) event_log("line paused, waiting for participants");
}

/* Разобрать сообщение участника, 1 - он выполнил задание */
static int handle_worker(Link *link, const char *msg, const Peer *from, int *worker_id, int *verdict)
{
    char cmd[16];
    int id;
    long long seq = 0;
    int res = CHECK_OK;

    if (sscanf(msg, "%15s %d %lld %d", cmd, &id, &seq, &res) < 2 || id < 0 || id >= MAX_WORKERS) return 0;

    Slot *slot = &link->slots[id];
    int same = net_same_peer(&slot->peer, from);

    if (!strcmp(cmd, "BYE")) {
        if (slot->online && same) set_offline(link, id);
        return 0;
    }

    /* это место уже занято другим работающим клиентом */
    if (slot->online && !same) {
        net_send_to(link->fd, from, "REJECT");
        return 0;
    }

    slot->peer = *from;
    slot->last_seen = net_now_ms();

    if (!slot->online) {
        slot->online = 1;
        printf("%s connected\n", worker_name(id));
        event_log("%s connected", worker_name(id));
        if (line_ready(link)) event_log("all participants are online");
    }

    if (!strcmp(cmd, "HELLO")) {
        /* участник свободен: если для него есть задание, значит оно ещё не отправлено,
           потерялось или участник перезапущен */
        if (slot->job_seq && line_ready(link)) send_job(link, id);
        else net_send_to(link->fd, from, "WAIT");
    }
    else if (!strcmp(cmd, "BUSY")) {
        net_send_to(link->fd, from, "WAIT");
    }
    else if (!strcmp(cmd, "DONE")) {
        net_send_to(link->fd, from, "ACK %lld", seq);

        /* повторный DONE (потерялся ACK) второй раз не засчитываем */
        if (slot->job_seq && seq == slot->job_seq) {
            slot->job_seq = 0;
            printf("%s reports: done (item %d)\n", worker_name(id), slot->job_item);
            *worker_id = id;
            *verdict = res;
            
            return 1;
        }
    }

    return 0;
}

/* Принять одно сообщение из сети: 1 - участник закончил задание, 0 - нет */
int link_wait_done(Link *link, int timeout_ms, int *worker_id, int *verdict)
{
    char msg[MSG_SIZE];
    Peer from;
    int result = 0;

    if (net_recv(link->fd, msg, &from, timeout_ms)) {
        if (!strncmp(msg, "WATCH", 5)) observer_handle(msg, &from);
        else result = handle_worker(link, msg, &from, worker_id, verdict);
    }

    long long now = net_now_ms();
    for (int i = 0; i < MAX_WORKERS; ++i) {
        if (link->slots[i].online && now - link->slots[i].last_seen > OFFLINE_MS) {
            set_offline(link, i);
        }
    }

    return result;
}

/* Сколько участников сейчас подключено */
int link_online(const Link *link)
{
    int count = 0;
    for (int i = 0; i < MAX_WORKERS; ++i) count += link->slots[i].online;

    return count;
}

/* Сообщить всем о завершении сервера и закрыть сокет */
void link_stop(Link *link)
{
    /* датаграмма может потеряться, поэтому повторяем несколько раз */
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < MAX_WORKERS; ++i) {
            if (link->slots[i].online) net_send_to(link->fd, &link->slots[i].peer, "STOP");
        }
        observer_stop();
    }

    close(link->fd);
    link->fd = -1;
}
