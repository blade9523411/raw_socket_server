#include "server.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static server_t g_server;

static void handle_sigint(int sig) {
    (void)sig;
    server_stop();
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    char *end;
    long  port = strtol(argv[1], &end, 10);
    if (*end != '\0' || port <= 0 || port > 65535) {
        fprintf(stderr, "Invalid port: %s\n", argv[1]);
        return 1;
    }

    struct sigaction sa;
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    if (server_init(&g_server, (int)port) < 0) {
        return 1;
    }

    server_run(&g_server);
    server_shutdown(&g_server);

    return 0;
}
