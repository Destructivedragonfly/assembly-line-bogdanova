#ifndef PROCESS_H
#define PROCESS_H

#include <signal.h>
#include <time.h>

#include "link.h"
#include "members.h"


/* Состояние полного процесса */
typedef struct Process {
    Part parts[MAX_PARTS]; /* массив всех деталей */
    int part_count; /* сколько создано деталей */

    Machine machines[NUM_MACHINES];
    Inspector inspectors[NUM_INSPECTORS];
    AssemblyPost assembly_posts[NUM_ASM];
    Robot robots[NUM_ROBOTS];
    Buffer buffers[NUM_PART_TYPES];

    IntQueue robot_queue; /* очередь деталей, ждущих робота */

    double now; /* текущее модельное время */
    double offline_time; /* сколько модельного времени ждали отключившихся участников */
    struct timespec start_time; /* реальный момент начала моделирования */
    int delay_ms; /* реальных миллисекунд на единицу модельного времени */

    int pending; /* сколько занятий ещё впереди или идёт */

    int products_started; /* сколько изделий уже поставлено на сборку */
    int products_done; /* сколько изделий полностью выпущено */
    int next_product_num; /* номер следующего изделия */

    int next_machine[NUM_MACHINE_TYPES]; /* round-robin по станкам каждого типа */
    int next_inspector; /* round-robin по контролёрам */

    int total_events; /* кол-во завершённых занятий (бывших событий) */

    int plan_warned; /* уже сообщили, что план невыполним */
    char end_reason[128]; /* почему закончилось моделирование */

    int stop;
} Process;

void process_init(Process *proc, int delay_ms);
void process_run(Process *proc, Link *link, volatile sig_atomic_t *interrupted);
void process_print_stats(const Process *proc);
void event_log(const char *fmt, ...);

#endif
