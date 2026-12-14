CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Iheaders
all: server worker client

server: src/server.c src/process.c src/link.c src/observer.c src/event.c src/queue.c src/net.c headers/*.h
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

worker: src/worker.c src/net.c headers/*.h
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

client: src/client.c src/net.c headers/*.h
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)

clean:
	rm -rf server worker client logs
