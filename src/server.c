#include "server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;

void server_stop(void) {
    g_running = 0;
}

static int set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static void client_add(server_t *srv, int fd) {
    if (fd < 0 || fd >= MAX_CLIENTS) {
        fprintf(stderr, "client fd %d out of range, dropping\n", fd);
        close(fd);
        return;
    }
    srv->clients[fd].fd     = fd;
    srv->clients[fd].active = 1;
    if (fd > srv->max_fd) {
        srv->max_fd = fd;
    }
}

static void client_remove(server_t *srv, int fd) {
    close(fd);
    srv->clients[fd].active = 0;
    srv->clients[fd].fd     = -1;

    if (fd == srv->max_fd) {
        while (srv->max_fd > srv->listen_fd &&
               !srv->clients[srv->max_fd].active) {
            srv->max_fd--;
        }
    }
}

static void handle_client(server_t *srv, int fd) {
    char    buf[BUFFER_SIZE];
    ssize_t n = recv(fd, buf, sizeof(buf), 0);

    if (n == 0) {
        client_remove(srv, fd);
        return;
    }

    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return;
        client_remove(srv, fd);
        return;
    }

    const char *response;
    ssize_t     rlen;

    if (n >= 4 && memcmp(buf, "PING", 4) == 0 &&
        (n == 4 || buf[4] == '\n' || buf[4] == '\r')) {
        response = "PONG\n";
        rlen     = 5;
    } else {
        response = buf;
        rlen     = n;
    }

    ssize_t sent = 0;
    while (sent < rlen) {
        ssize_t r = send(fd, response + sent, (size_t)(rlen - sent), 0);
        if (r < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            client_remove(srv, fd);
            return;
        }
        sent += r;
    }
}

int server_init(server_t *srv, int port) {
    memset(srv, 0, sizeof(*srv));
    for (int i = 0; i < MAX_CLIENTS; i++) {
        srv->clients[i].fd = -1;
    }

    srv->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (srv->listen_fd < 0) {
        perror("socket");
        return -1;
    }

    int opt = 1;
    if (setsockopt(srv->listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) < 0) {
        perror("setsockopt SO_REUSEADDR");
        close(srv->listen_fd);
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons((uint16_t)port);

    if (bind(srv->listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(srv->listen_fd);
        return -1;
    }

    if (listen(srv->listen_fd, BACKLOG) < 0) {
        perror("listen");
        close(srv->listen_fd);
        return -1;
    }

    if (set_nonblocking(srv->listen_fd) < 0) {
        perror("fcntl (listen_fd)");
        close(srv->listen_fd);
        return -1;
    }

    srv->max_fd = srv->listen_fd;

    printf("Listening on port    : %d\n", port);
    printf("Backlog              : %d\n", BACKLOG);
    printf("Mode                 : non-blocking select loop\n");

    return 0;
}

void server_run(server_t *srv) {
    fd_set readfds;

    while (g_running) {
        FD_ZERO(&readfds);
        FD_SET(srv->listen_fd, &readfds);

        for (int i = 0; i <= srv->max_fd; i++) {
            if (srv->clients[i].active) {
                FD_SET(i, &readfds);
            }
        }

        int ready = select(srv->max_fd + 1, &readfds, NULL, NULL, NULL);

        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }

        if (FD_ISSET(srv->listen_fd, &readfds)) {
            for (;;) {
                struct sockaddr_in client_addr;
                socklen_t          addrlen = sizeof(client_addr);
                int client_fd = accept(srv->listen_fd,
                                       (struct sockaddr *)&client_addr,
                                       &addrlen);
                if (client_fd < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    perror("accept");
                    break;
                }

                if (set_nonblocking(client_fd) < 0) {
                    perror("fcntl (client_fd)");
                    close(client_fd);
                    continue;
                }

                client_add(srv, client_fd);
            }
        }

        for (int i = 0; i <= srv->max_fd; i++) {
            if (i != srv->listen_fd &&
                srv->clients[i].active &&
                FD_ISSET(i, &readfds)) {
                handle_client(srv, i);
            }
        }
    }
}

void server_shutdown(server_t *srv) {
    for (int i = 0; i <= srv->max_fd; i++) {
        if (srv->clients[i].active) {
            close(i);
            srv->clients[i].active = 0;
        }
    }
    close(srv->listen_fd);
    printf("\nServer shutdown complete.\n");
}
