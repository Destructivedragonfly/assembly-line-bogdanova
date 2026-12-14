#ifndef OBSERVER_H
#define OBSERVER_H

#include "net.h"


/* Наблюдатели: сервер рассылает по UDP события подключённым клиентам */
void observer_start(int fd);
void observer_handle(const char *msg, const Peer *from); /* запрос от наблюдателя */
void observer_log(const char *line); /* передать событие клиентам */
void observer_stop(void);

#endif
