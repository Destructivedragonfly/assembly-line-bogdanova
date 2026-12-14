#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "net.h"


#define REQUEST_MS 200 /* как часто запрашиваем следующие события */

static volatile sig_atomic_t interrupted;

static void on_signal(int sig)
{
    (void)sig;
    interrupted = 1;
}

/* Вывод формата запуска программы */
static void usage(const char *name)
{
    fprintf(stderr, "Usage: %s -a SERVER_IP -p PORT\n", name);
}

int main(int argc, char **argv)
{
    const char *ip = NULL;
    const char *port = NULL;

    /* Разбираем аргументы командной строки */
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-a") && i + 1 < argc) {
            ip = argv[++i];
        }
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            port = argv[++i];
        }
        else {
            usage(argv[0]);
            return 1;
        }
    }

    if (!ip || !port) {
        usage(argv[0]);
        return 1;
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    setvbuf(stdout, NULL, _IOLBF, 0);

    int fd = net_open_client(ip, port);
    if (fd < 0) return 1;

    printf("Observer: server %s:%s. Waiting for events...\n", ip, port);

    long next = 0; /* номер следующего ожидаемого события */
    long long next_send = 0;
    long long last_reply = 0;

    /* Получаем события от сервера */
    while (!interrupted) {
        long long now = net_now_ms();

        if (now >= next_send) {
            net_send(fd, "WATCH %ld", next);
            next_send = now + REQUEST_MS;
        }

        if (last_reply && now - last_reply > SERVER_TIMEOUT_MS) {
            printf("Server is not responding\n");
            break;
        }

        char msg[MSG_SIZE];
        if (!net_recv(fd, msg, NULL, (int)(next_send - now))) continue;
        last_reply = net_now_ms();

        long num;
        int pos = 0;

        /* Завершаем работу после остановки сервера */
        if (!strcmp(msg, "STOP")) {
            printf("SERVER_STOP\n");
            break;
        }
        else if (!strcmp(msg, "SERVER_BUSY")) {
            printf("SERVER_BUSY\n");
            break;
        }
        else if (sscanf(msg, "SKIP %ld", &num) == 1) {
            next = num;
        }
        else if (sscanf(msg, "EVENT %ld", &num) == 1 && num > next) {
            /* что-то потерялось: запрашиваем повтор, не дожидаясь обычного срока */
            if (next_send > last_reply + RETRY_MS / 5) next_send = last_reply + RETRY_MS / 5;
        }
        else if (sscanf(msg, "EVENT %ld %n", &num, &pos) == 1 && num == next) {
            /* печатаем строго по порядку: повторы и пропуски отбрасываем */
            printf("%s\n", msg + pos);
            next++;
            /* если поток прервётся, скоро спросим продолжение */
            next_send = last_reply + RETRY_MS / 5;
        }
    }

    close(fd);
    return 0;
}
