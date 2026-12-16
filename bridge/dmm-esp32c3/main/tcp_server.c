/*
 * DMM1 TCP server (lwIP sockets, one task, select()). See tcp_server.h.
 *
 * SPDX-License-Identifier: MIT
 */
#include "tcp_server.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include "bridge.h"

static const char *TAG = "tcp";

#define MAX_CLIENTS 4
#define IDLE_CLOSE_MS 60000u /* drop a client that has sent nothing for 60 s */

typedef struct {
    int fd;
    uint32_t last_ms;
    dmm_conn_t conn;
} client_t;

static int send_all(int fd, const char *p, size_t n)
{
    while (n) {
        int w = send(fd, p, n, 0);
        if (w <= 0)
            return 0;
        p += w;
        n -= (size_t)w;
    }
    return 1;
}

/* Returns 0 if the client should be closed. */
static int handle_input(client_t *c, const uint8_t *in, size_t n)
{
    char out[2 * (DMM_LINE_MAX + 1)];
    while (n) {
        size_t used = 0;
        dmm_hub_t *h = bridge_hub_lock();
        size_t w = dmm_conn_feed(&c->conn, h, bridge_now_ms(), in, n, out,
                                 sizeof(out), &used);
        bridge_hub_unlock();
        if (w && !send_all(c->fd, out, w))
            return 0;
        if (used == 0 && w == 0)
            break; /* cannot happen with this buffer size; never spin */
        in += used;
        n -= used;
    }
    return 1;
}

static void close_client(client_t *c)
{
    if (c->fd >= 0) {
        shutdown(c->fd, SHUT_RDWR);
        close(c->fd);
    }
    c->fd = -1;
}

static void server_task(void *arg)
{
    uint16_t port = (uint16_t)(uintptr_t)arg;
    client_t cl[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; i++)
        cl[i].fd = -1;

    int ls = -1;
    for (;;) {
        if (ls < 0) {
            ls = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
            if (ls < 0) {
                ESP_LOGE(TAG, "socket: errno %d", errno);
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            int one = 1;
            setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            struct sockaddr_in a;
            memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_ANY);
            a.sin_port = htons(port);
            if (bind(ls, (struct sockaddr *)&a, sizeof(a)) != 0 ||
                listen(ls, 2) != 0) {
                ESP_LOGE(TAG, "bind/listen on %u: errno %d", port, errno);
                close(ls);
                ls = -1;
                vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }
            ESP_LOGI(TAG, "listening on port %u", port);
        }

        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(ls, &rf);
        int maxfd = ls;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (cl[i].fd >= 0) {
                FD_SET(cl[i].fd, &rf);
                if (cl[i].fd > maxfd)
                    maxfd = cl[i].fd;
            }
        }
        struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
        int n = select(maxfd + 1, &rf, NULL, NULL, &tv);
        if (n < 0) {
            ESP_LOGW(TAG, "select: errno %d", errno);
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        uint32_t now = bridge_now_ms();

        if (n > 0 && FD_ISSET(ls, &rf)) {
            struct sockaddr_in peer;
            socklen_t pl = sizeof(peer);
            int fd = accept(ls, (struct sockaddr *)&peer, &pl);
            if (fd >= 0) {
                int slot = -1;
                for (int i = 0; i < MAX_CLIENTS; i++)
                    if (cl[i].fd < 0) {
                        slot = i;
                        break;
                    }
                if (slot < 0) {
                    close(fd); /* full */
                } else {
                    int one = 1;
                    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                    struct timeval st = {.tv_sec = 2, .tv_usec = 0};
                    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &st, sizeof(st));
                    cl[slot].fd = fd;
                    cl[slot].last_ms = now;
                    dmm_conn_init(&cl[slot].conn);
                }
            }
        }

        for (int i = 0; i < MAX_CLIENTS; i++) {
            client_t *c = &cl[i];
            if (c->fd < 0)
                continue;
            if (n > 0 && FD_ISSET(c->fd, &rf)) {
                uint8_t buf[64];
                int r = recv(c->fd, buf, sizeof(buf), 0);
                if (r <= 0 || !handle_input(c, buf, (size_t)r)) {
                    close_client(c);
                    continue;
                }
                c->last_ms = now;
            } else if ((uint32_t)(now - c->last_ms) >= IDLE_CLOSE_MS) {
                close_client(c);
            }
        }
    }
}

void tcp_server_start(uint16_t port)
{
    BaseType_t ok = xTaskCreate(server_task, "dmm_tcp", 4096,
                                (void *)(uintptr_t)port, 5, NULL);
    if (ok != pdPASS)
        ESP_LOGE(TAG, "could not start the server task");
}
