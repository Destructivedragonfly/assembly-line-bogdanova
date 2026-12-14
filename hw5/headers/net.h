#ifndef NET_H
#define NET_H

#include <signal.h>
#include <sys/socket.h>

#include "params.h"


#define MSG_SIZE 600 /* макс размер одной датаграммы */

#define HEARTBEAT_MS 500 /* как часто занятый участник напоминает о себе */
#define RETRY_MS 100 /* как часто повторяем то, что ждёт ответа */
#define OFFLINE_MS 3000 /* столько тишины - участник считается отключившимся */
#define SERVER_TIMEOUT_MS 5000 /* столько тишины - сервер считается недоступным */

/* Адрес собеседника: в UDP соединений нет, поэтому помним, кому отвечать */
typedef struct {
    struct sockaddr_storage addr;
    socklen_t len;
} Peer;

long long net_now_ms(void);
int net_open_server(const char *ip, const char *port);
int net_open_client(const char *ip, const char *port);
void net_send(int fd, const char *fmt, ...); /* для клиентов (сокет после connect) */
void net_send_to(int fd, const Peer *peer, const char *fmt, ...); /* для сервера */
int net_recv(int fd, char *msg, Peer *peer, int timeout_ms); /* 1 - получено, 0 - нет */
int net_same_peer(const Peer *a, const Peer *b);
const char *worker_name(int worker_id); /* например "machine 2" */

#endif
