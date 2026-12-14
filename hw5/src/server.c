#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "process.h"
#include "link.h"
#include "observer.h"


#define LINGER_MS 1000 /* сколько ещё отвечаем наблюдателям после конца моделирования */

static volatile sig_atomic_t interrupted;

/* Ctrl+C или SIGTERM: только поднимаем флаг, остальное делает основной цикл */
static void on_signal(int sig)
{
    (void)sig;
    interrupted = 1;
}

/* Вывод формата запуска программы */
static void usage(const char *name)
{
    fprintf(stderr, "Usage: %s -a IP -p PORT [-d DELAY_MS]\n", name);
}

int main(int argc, char **argv)
{
    const char *ip = NULL;
    const char *port = NULL;
    int delay = 100; /* реальных миллисекунд на единицу модельного времени */

    /* Разбираем аргументы командной строки */
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-a") && i + 1 < argc) {
            ip = argv[++i];
        }
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            port = argv[++i];
        }
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) {
            delay = atoi(argv[++i]);
        }
        else {
            usage(argv[0]);
            return 1;
        }
    }

    if (!ip || !port || delay < 1) {
        usage(argv[0]);
        return 1;
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    setvbuf(stdout, NULL, _IONBF, 0);

    static Link link;
    if (!link_start(&link, ip, port)) return 1;
    observer_start(link.fd);

    printf("Server started: %s:%s\n", ip, port);
    printf("Waiting for %d participants...\n", MAX_WORKERS);

    /* Линия запускается, когда подключились все участники */
    int worker_id, verdict;
    while (!interrupted && link_online(&link) < MAX_WORKERS) {
        link_wait_done(&link, 100, &worker_id, &verdict);
    }

    /* Моделирование линии */
    static Process proc;
    process_init(&proc, delay);

    if (!interrupted) {
        printf("All participants connected, line started\n");
        event_log("Line started; plan: %d products", PLAN);

        process_run(&proc, &link, &interrupted);

        /* Завершение: выводим итог, прощаемся с клиентами */
        process_print_stats(&proc);
        event_log("Line finished: produced %d of %d", proc.products_done, PLAN);
        printf("Line finished\n");

        /* наблюдатели успевают запросить потерянные события */
        long long until = net_now_ms() + LINGER_MS;
        while (net_now_ms() < until) link_wait_done(&link, 50, &worker_id, &verdict);
    }

    link_stop(&link);
    printf("Server stopped\n");

    return proc.products_done == PLAN ? 0 : 2;
}
