#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "net.h"


static volatile sig_atomic_t interrupted;

static void on_signal(int sig)
{
    (void)sig;
    interrupted = 1;
}

/* Вывод формата запуска программы */
static void usage(const char *name)
{
    fprintf(stderr, "Usage: %s -a SERVER_IP -p PORT -t machine|inspector|robot|assembly -n NUMBER\n", name);
}

/* Номер участника по типу и номеру внутри типа, -1 - такого нет */
static int find_worker(const char *type, int num)
{
    static const char *types[] = {"machine", "inspector", "robot", "assembly"};
    static const int first[] = {WORKER_MACHINE, WORKER_INSPECTOR, WORKER_ROBOT, WORKER_ASSEMBLY};
    static const int count[] = {NUM_MACHINES, NUM_INSPECTORS, NUM_ROBOTS, NUM_ASM};

    for (int i = 0; i < 4; ++i) {
        if (!strcmp(type, types[i]) && num >= 0 && num < count[i]) return first[i] + num;
    }

    return -1;
}

/* Контролёр сам решает, годна ли деталь, а если нет - переделывать её или списать */
static int check_part(int item)
{
    if ((double)rand() / RAND_MAX >= PROB_DEFECT) {
        printf("part %d is ok\n", item);
        return CHECK_OK;
    }
    if ((double)rand() / RAND_MAX < PROB_REDO) {
        printf("part %d is bad: rework\n", item);
        return CHECK_REWORK;
    }

    printf("part %d is bad: scrap\n", item);
    return CHECK_SCRAP;
}

/* Участник ждёт задание, выполняет его (по сути спит) и сообщает серверу.
   Ожидание не блокирующее, чтобы во время работы отвечать серверу */
static void worker_run(int fd, int id)
{
    enum { IDLE, WORKING, REPORTING } state = IDLE;

    long long seq = 0; /* номер последнего задания */
    long long job_end = 0; /* когда задание будет выполнено */
    long long next_send = 0; /* когда снова напомнить о себе */
    long long last_reply = 0; /* 0 - сервер ещё ни разу не ответил */
    int rejected = 0;
    int item = 0; /* номер детали или изделия в текущем задании */
    int verdict = CHECK_OK; /* заключение, если участник - контролёр */

    while (!interrupted) {
        long long now = net_now_ms();

        if (state == WORKING && now >= job_end) {
            state = REPORTING;
            next_send = now;
            printf("job done\n");
            if (id >= WORKER_INSPECTOR && id < WORKER_ROBOT) verdict = check_part(item);
        }

        /* повторяем текущее состояние: так переживаем потерю любой датаграммы */
        if (now >= next_send) {
            if (state == IDLE) net_send(fd, "HELLO %d", id);
            else if (state == WORKING) net_send(fd, "BUSY %d %lld", id, seq);
            else net_send(fd, "DONE %d %lld %d", id, seq, verdict);
            /* пока ждём задание или подтверждение, повторяем чаще: потеря почти не задерживает линию */
            next_send = now + (state == WORKING ? HEARTBEAT_MS : RETRY_MS);
        }

        if (last_reply && now - last_reply > SERVER_TIMEOUT_MS) {
            printf("Server is not responding\n");
            return;
        }

        long long wake = next_send;
        if (state == WORKING && job_end < wake) wake = job_end;
        long long timeout = wake - now;
        if (timeout < 0) timeout = 0;

        char msg[MSG_SIZE];
        if (!net_recv(fd, msg, NULL, (int)timeout)) continue;

        if (!last_reply) printf("Connected to server as %s\n", worker_name(id));
        last_reply = net_now_ms();

        long long num;
        long ms;
        int job_item;

        if (!strcmp(msg, "STOP")) {
            printf("SERVER_STOP\n");
            return;
        }
        else if (!strcmp(msg, "REJECT")) {
            if (!rejected) printf("%s is already connected, waiting...\n", worker_name(id));
            rejected = 1;
        }
        else if (sscanf(msg, "JOB %lld %ld %d", &num, &ms, &job_item) == 3 && num > seq) {
            seq = num;
            item = job_item;
            state = WORKING;
            job_end = last_reply + ms;
            next_send = last_reply; /* сразу подтверждаем получение */
            printf("job received: item %d, %ld ms\n", item, ms);
        }
        else if (sscanf(msg, "ACK %lld", &num) == 1 && state == REPORTING && num == seq) {
            state = IDLE;
        }
    }

    net_send(fd, "BYE %d", id); /* прервали вручную: сервер узнает об этом сразу */
    printf("Disconnected\n");
}

int main(int argc, char **argv)
{
    const char *ip = NULL;
    const char *port = NULL;
    const char *type = NULL;
    int num = -1;

    /* Разбираем аргументы командной строки */
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-a") && i + 1 < argc) {
            ip = argv[++i];
        }
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) {
            port = argv[++i];
        }
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) {
            type = argv[++i];
        }
        else if (!strcmp(argv[i], "-n") && i + 1 < argc) {
            num = atoi(argv[++i]);
        }
        else {
            usage(argv[0]);
            return 1;
        }
    }

    int id = type ? find_worker(type, num) : -1;
    if (!ip || !port || id < 0) {
        usage(argv[0]);
        return 1;
    }

    srand((unsigned)time(NULL) ^ ((unsigned)getpid() << 8)); /* у каждого клиента свои случайные числа */

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    setvbuf(stdout, NULL, _IOLBF, 0);

    int fd = net_open_client(ip, port);
    if (fd < 0) return 1;

    printf("%s: waiting for server %s:%s...\n", worker_name(id), ip, port);
    worker_run(fd, id);

    close(fd);
    return 0;
}
