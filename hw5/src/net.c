#define _POSIX_C_SOURCE 200809L

#include <netdb.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "net.h"


/* Монотонное время в миллисекундах */
long long net_now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);

    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Создать UDP-сокет: сервер занимает адрес (bind), клиент запоминает адрес сервера (connect) */
static int open_socket(const char *ip, const char *port, int is_server)
{
    struct addrinfo hints, *res = NULL, *p;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    if (is_server) hints.ai_flags = AI_PASSIVE;

    int err = getaddrinfo(ip, port, &hints, &res);
    if (err != 0) {
        fprintf(stderr, "Invalid address: %s\n", gai_strerror(err));
        return -1;
    }

    /* берём первый подходящий адрес */
    int fd = -1;
    for (p = res; p; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd < 0) continue;

        int ok = is_server ? bind(fd, p->ai_addr, p->ai_addrlen)
                           : connect(fd, p->ai_addr, p->ai_addrlen);
        if (ok == 0) break;

        close(fd);
        fd = -1;
    }

    freeaddrinfo(res);

    if (fd < 0) perror("Failed to open UDP socket");
    return fd;
}

int net_open_server(const char *ip, const char *port)
{
    return open_socket(ip, port, 1);
}

int net_open_client(const char *ip, const char *port)
{
    return open_socket(ip, port, 0);
}

/* Отправить текстовое сообщение серверу. Потерю переживаем повторной отправкой */
void net_send(int fd, const char *fmt, ...)
{
    char msg[MSG_SIZE];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    send(fd, msg, strlen(msg), 0);
}

/* Отправить текстовое сообщение конкретному клиенту */
void net_send_to(int fd, const Peer *peer, const char *fmt, ...)
{
    char msg[MSG_SIZE];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    sendto(fd, msg, strlen(msg), 0, (const struct sockaddr *)&peer->addr, peer->len);
}

/* Подождать датаграмму не дольше timeout_ms. peer может быть NULL */
int net_recv(int fd, char *msg, Peer *peer, int timeout_ms)
{
    struct pollfd p = { fd, POLLIN, 0 };
    if (poll(&p, 1, timeout_ms) <= 0) return 0;

    Peer from;
    memset(&from, 0, sizeof(from));
    from.len = sizeof(from.addr);

    ssize_t n = recvfrom(fd, msg, MSG_SIZE - 1, 0, (struct sockaddr *)&from.addr, &from.len);
    if (n <= 0) return 0; /* например, сервер ещё не запущен */

    msg[n] = '\0';
    if (peer) *peer = from;
    return 1;
}

/* Один и тот же ли это клиент (адрес и порт) */
int net_same_peer(const Peer *a, const Peer *b)
{
    return a->len == b->len && !memcmp(&a->addr, &b->addr, a->len);
}

/* Имя участника по его номеру */
const char *worker_name(int worker_id)
{
    static char name[32];

    if (worker_id < WORKER_INSPECTOR) {
        snprintf(name, sizeof(name), "machine %d", worker_id - WORKER_MACHINE);
    }
    else if (worker_id < WORKER_ROBOT) {
        snprintf(name, sizeof(name), "inspector %d", worker_id - WORKER_INSPECTOR);
    }
    else if (worker_id < WORKER_ASSEMBLY) {
        snprintf(name, sizeof(name), "robot %d", worker_id - WORKER_ROBOT);
    }
    else {
        snprintf(name, sizeof(name), "assembly %d", worker_id - WORKER_ASSEMBLY);
    }

    return name;
}
