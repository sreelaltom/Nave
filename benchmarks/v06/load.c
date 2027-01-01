// A closed-loop HTTP load generator: load PORT CONNECTIONS SECONDS METHOD PATH BODY
// Every connection sends a request, waits for the whole response and repeats.
// Prints requests, responses without status 2xx, and the median and 99th
// percentile latency in microseconds.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3;
}
static int order(const void *a, const void *b) { return (*(const float *)a > *(const float *)b) - (*(const float *)a < *(const float *)b); }

int main(int argc, char **argv) {
    enum { SIZE = 1 << 20, MOST = 20000000 };
    if (argc != 7) return 2;
    int count = atoi(argv[2]);
    char request[4096];
    int length = snprintf(request, sizeof(request), "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept: */*\r\nUser-Agent: load\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s",
                          argv[4], argv[5], strlen(argv[6]), argv[6]);
    struct pollfd *items = calloc((size_t)count, sizeof(*items));
    struct { double start; int size; char *data; } *clients = calloc((size_t)count, sizeof(*clients));
    float *times = malloc(MOST * sizeof(float));
    long done = 0, failed = 0;
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons((unsigned short)atoi(argv[1])), .sin_addr = {htonl(INADDR_LOOPBACK)}};
    for (int i = 0; i < count; ++i) {
        int on = 1;
        items[i].fd = socket(AF_INET, SOCK_STREAM, 0);
        items[i].events = POLLIN;
        if (connect(items[i].fd, (struct sockaddr *)&address, sizeof(address))) { perror("connect"); return 1; }
        setsockopt(items[i].fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
        clients[i].data = malloc(SIZE);
    }
    double end = now() + atof(argv[3]) * 1e6;
    for (int i = 0; i < count; ++i) {
        clients[i].start = now();
        if (write(items[i].fd, request, (size_t)length) != length) return 1;
    }
    while (now() < end && done < MOST) {
        poll(items, (nfds_t)count, 100);
        for (int i = 0; i < count; ++i) {
            if (!items[i].revents) continue;
            ssize_t size = read(items[i].fd, clients[i].data + clients[i].size, (size_t)(SIZE - 1 - clients[i].size));
            if (size <= 0) { fprintf(stderr, "connection closed\n"); return 1; }
            clients[i].size += (int)size;
            clients[i].data[clients[i].size] = 0;
            char *head = strstr(clients[i].data, "\r\n\r\n"), *field = strcasestr(clients[i].data, "content-length:");
            if (!head || clients[i].size < head + 4 - clients[i].data + (field && field < head ? atoi(field + 15) : 0)) continue;
            double at = now();
            times[done++] = (float)(at - clients[i].start);
            failed += clients[i].data[9] != '2';
            clients[i].size = 0;
            clients[i].start = at;
            if (write(items[i].fd, request, (size_t)length) != length) return 1;
        }
    }
    qsort(times, (size_t)done, sizeof(float), order);
    printf("%ld %ld %.0f %.0f\n", done, failed, done ? times[done / 2] : 0, done ? times[done * 99 / 100] : 0);
}
