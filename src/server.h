#ifndef SERVER_H
#define SERVER_H

#include <sys/select.h>

#define BUFFER_SIZE  4096
#define BACKLOG      128
#define MAX_CLIENTS  FD_SETSIZE

typedef struct {
    int fd;
    int active;
} client_t;

typedef struct {
    int      listen_fd;
    int      max_fd;
    client_t clients[MAX_CLIENTS];
} server_t;

int  server_init(server_t *srv, int port);
void server_run(server_t *srv);
void server_shutdown(server_t *srv);
void server_stop(void);

#endif /* SERVER_H */
