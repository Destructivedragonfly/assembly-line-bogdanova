#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>

#include "observer.h"


#define MAX_CLIENTS 32 /* макс клиентов */
#define HISTORY_SIZE 2000 /* количество сохранённых событий */
#define LINE_SIZE 512 /* размер буфера */
#define BATCH_SIZE 50 /* сколько событий отдаём за один запрос */

typedef struct {
    Peer peer;
    int active;
    long long last_seen;
} Client;

static int server_fd = -1;
static Client clients[MAX_CLIENTS];
static char history[HISTORY_SIZE][LINE_SIZE]; /* кольцо последних событий */
static long history_total; /* сколько событий было всего, номер следующего */


void observer_start(int fd)
{
    server_fd = fd;
    memset(clients, 0, sizeof(clients));
    history_total = 0;
}

static void send_event(const Peer *peer, long num)
{
    net_send_to(server_fd, peer, "EVENT %ld %s", num, history[num % HISTORY_SIZE]);
}

/* Замолчавшие наблюдатели освобождают место */
static void drop_silent(void)
{
    long long now = net_now_ms();

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active && now - clients[i].last_seen > OFFLINE_MS) {
            clients[i].active = 0;
            printf("observer disconnected\n");
        }
    }
}

/* Наблюдатель сообщает номер следующего нужного ему события: "WATCH n" */
void observer_handle(const char *msg, const Peer *from)
{
    long next;
    if (sscanf(msg, "WATCH %ld", &next) != 1 || next < 0) return;

    drop_silent();

    /* ищем этого клиента или свободное место для него */
    int slot = -1;
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active && net_same_peer(&clients[i].peer, from)) {
            slot = i;
            break;
        }
        if (!clients[i].active && slot < 0) slot = i;
    }

    if (slot < 0) {
        net_send_to(server_fd, from, "SERVER_BUSY");
        return;
    }

    if (!clients[slot].active) printf("observer connected\n");
    clients[slot].peer = *from;
    clients[slot].active = 1;
    clients[slot].last_seen = net_now_ms();

    /* самые старые события уже могли быть затёрты */
    long oldest = history_total > HISTORY_SIZE ? history_total - HISTORY_SIZE : 0;
    if (next < oldest) {
        next = oldest;
        net_send_to(server_fd, from, "SKIP %ld", next);
    }

    if (next >= history_total) {
        net_send_to(server_fd, from, "WAIT");
        return;
    }

    /* новый клиент получает историю, отставший - потерянные датаграммы */
    for (long i = next; i < history_total && i < next + BATCH_SIZE; ++i) {
        send_event(from, i);
    }
}

/* Запомнить событие в истории и разослать его всем клиентам */
void observer_log(const char *line)
{
    if (server_fd < 0) return;

    snprintf(history[history_total % HISTORY_SIZE], LINE_SIZE, "%s", line);
    history_total++;

    drop_silent();

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active) send_event(&clients[i].peer, history_total - 1);
    }
}

/* Сообщить наблюдателям о завершении сервера */
void observer_stop(void)
{
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active) net_send_to(server_fd, &clients[i].peer, "STOP");
    }
}
