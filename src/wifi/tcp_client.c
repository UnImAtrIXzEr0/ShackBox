/* One outgoing TCP exchange at a time: see tcp_client.h */
#define LOG_TAG "tcp"
#include "FreeRTOS.h"
#include "task.h"
#include "heap_room.h"
#include "lib.h"
#include "log.h"
#include "nwp.h"
#include "tcp_client.h"
#include <ti/drivers/net/wifi/simplelink.h>

enum { P_IDLE, P_START, P_CONNECT, P_SEND, P_RECV };

/* what was asked, under the critical section */
static struct {
    int want;
    uint32_t gen;                       /* counts the jobs */
    char host[TCP_CLIENT_HOST_MAX + 1];
    uint32_t ip;
    uint16_t port;
    int out_n, stop_n, stop_lf;
    uint32_t timeout_ms;
} req;

static struct {
    uint8_t out[TCP_CLIENT_OUT_MAX];
    uint8_t in[TCP_CLIENT_IN_MAX];
} *buf;                                 /* from the heap at the first job */

/* the result, under the critical section */
static struct {
    enum tcp_client_state state;
    int in_n, err;
} res;
static int busy;                        /* the Wi-Fi task has the job (under the critical section) */
static int collected = 1;               /* the last job's result read by its asker, or given up */
static uint32_t done_ms;                /* when it ended */

/* the Wi-Fi task's own */
static int phase = P_IDLE, sd = -1, sent, got;
static uint32_t applied, t0, dest;
static char host[TCP_CLIENT_HOST_MAX + 1];
static uint16_t port;
static int out_n, stop_n, stop_lf;
static uint32_t timeout_ms;

static uint32_t now_ms(void)
{
    return xTaskGetTickCount() * portTICK_PERIOD_MS;
}

uint32_t tcp_client_start(const struct tcp_client_job *j)
{
    uint32_t ok = 0, now = now_ms();

    if (!buf && (!heap_room(sizeof *buf) || !(buf = pvPortMalloc(sizeof *buf)))) {
        LOGE("no memory for the buffers");
        return 0;
    }
    if (j->out_n <= 0 || j->out_n > TCP_CLIENT_OUT_MAX || j->stop_n <= 0 || j->stop_n > TCP_CLIENT_IN_MAX)
        return 0;
    taskENTER_CRITICAL();
    if (!busy && res.state != TCPC_RUNNING && (collected || now - done_ms > TCP_CLIENT_KEEP_MS)) {
        memcpy(buf->out, j->out, (unsigned)j->out_n);
        format(req.host, sizeof req.host, "%s", j->host ? j->host : "");
        req.ip = j->ip;
        req.port = j->port;
        req.out_n = j->out_n;
        req.stop_n = j->stop_n;
        req.stop_lf = j->stop_lf;
        req.timeout_ms = j->timeout_ms;
        req.want = 1;
        if (!++req.gen)
            req.gen++;                  /* 0 is no ticket */
        res.state = TCPC_RUNNING;
        res.in_n = res.err = 0;
        collected = 0;
        ok = req.gen;
    }
    taskEXIT_CRITICAL();
    if (ok)
        nwp_wake();
    return ok;
}

enum tcp_client_state tcp_client_result(uint32_t ticket, uint8_t *in, int cap, int *in_n, int *err)
{
    enum tcp_client_state s;
    int n = 0;

    taskENTER_CRITICAL();
    s = ticket && ticket == req.gen ? res.state : TCPC_CANCELLED;
    if (s != TCPC_RUNNING && s != TCPC_IDLE && ticket == req.gen && buf) {
        n = res.in_n < cap ? res.in_n : cap;
        memcpy(in, buf->in, (unsigned)n);
        collected = 1;                  /* the next job may start */
    }
    if (err)
        *err = ticket == req.gen ? res.err : 0;
    taskEXIT_CRITICAL();
    if (in_n)
        *in_n = n;
    return s;
}

void tcp_client_cancel(uint32_t ticket)
{
    taskENTER_CRITICAL();
    if (ticket && ticket == req.gen) {
        req.want = 0;
        if (!busy && res.state == TCPC_RUNNING)
            res.state = TCPC_CANCELLED; /* never begun */
        if (res.state != TCPC_RUNNING)
            collected = 1;              /* over, or never begun: nobody waits for it */
    }
    taskEXIT_CRITICAL();
    nwp_wake();
}

const char *tcp_client_name(enum tcp_client_state s)
{
    static const char *const names[] = {
        "idle", "running", "done", "no network", "name not found", "no socket", "connection refused",
        "timed out", "connection broke", "cancelled",
    };

    return (unsigned)s < sizeof names / sizeof names[0] ? names[s] : "?";
}

/* ------------------------------------------------------------ the Wi-Fi task */

static void finish(enum tcp_client_state s, int err)
{
    if (sd >= 0)
        sl_Close(sd);
    sd = -1;
    phase = P_IDLE;
    if (s != TCPC_DONE && s != TCPC_CANCELLED)
        LOGW("%lu.%lu.%lu.%lu:%u: %s (%d)", (unsigned long)(dest >> 24), (unsigned long)(dest >> 16 & 255),
             (unsigned long)(dest >> 8 & 255), (unsigned long)(dest & 255), (unsigned)port, tcp_client_name(s),
             err);
    taskENTER_CRITICAL();
    res.state = s;
    res.in_n = got;
    res.err = err;
    busy = 0;
    done_ms = now_ms();
    if (!req.want)
        collected = 1;                  /* given up: nobody waits for it */
    taskEXIT_CRITICAL();
}

/* the address and the socket, then the first connect: 1 if moved on */
static int begin(int have_ip)
{
    SlSockNonblocking_t nb = { .NonBlockingEnabled = 1 };
    int r;

    if (!have_ip) {
        finish(TCPC_NO_NET, 0);
        return 1;
    }
    if (!dest) {
        _u32 found = 0;

        /* waits for the NWP's DNS client */
        r = sl_NetAppDnsGetHostByName((_i8 *)host, (_u16)strlen(host), &found, SL_AF_INET);
        if (r < 0 || !found) {
            finish(TCPC_NO_HOST, r);
            return 1;
        }
        dest = found;
    }
    if ((sd = sl_Socket(SL_AF_INET, SL_SOCK_STREAM, SL_IPPROTO_TCP)) < 0) {
        r = sd;
        sd = -1;
        finish(TCPC_NO_SOCKET, r);
        return 1;
    }
    sl_SetSockOpt(sd, SL_SOL_SOCKET, SL_SO_NONBLOCKING, &nb, sizeof nb);
    phase = P_CONNECT;
    return 1;
}

int tcp_client_poll(int have_ip)
{
    int r;

    taskENTER_CRITICAL();
    if (req.want && req.gen != applied && phase == P_IDLE) {
        applied = req.gen;
        busy = 1;
        format(host, sizeof host, "%s", req.host);
        dest = req.ip;
        port = req.port;
        out_n = req.out_n;
        stop_n = req.stop_n;
        stop_lf = req.stop_lf;
        timeout_ms = req.timeout_ms;
        phase = P_START;
    }
    taskEXIT_CRITICAL();
    if (phase == P_IDLE)
        return 0;
    if (!req.want) {
        finish(TCPC_CANCELLED, 0);
        return 1;
    }
    if (phase == P_START) {
        t0 = now_ms();
        sent = got = 0;
        return begin(have_ip);
    }
    if (now_ms() - t0 > timeout_ms) {
        finish(got ? TCPC_DONE : TCPC_TIMEOUT, 0);
        return 1;
    }
    if (!have_ip) {
        finish(TCPC_NO_NET, 0);
        return 1;
    }
    if (phase == P_CONNECT) {
        SlSockAddrIn_t a;

        memset(&a, 0, sizeof a);
        a.sin_family = SL_AF_INET;
        a.sin_port = sl_Htons(port);
        a.sin_addr.s_addr = sl_Htonl(dest);
        r = sl_Connect(sd, (SlSockAddr_t *)&a, sizeof a);
        if (r == SL_ERROR_BSD_EALREADY)
            return 0;                   /* still connecting */
        if (r < 0 && r != SL_ERROR_BSD_EISCONN) {
            finish(TCPC_REFUSED, r);
            return 1;
        }
        phase = P_SEND;
    }
    if (phase == P_SEND) {
        r = sl_Send(sd, buf->out + sent, (_i16)(out_n - sent), 0);
        if (r == SL_ERROR_BSD_EAGAIN || r == SL_ERROR_BSD_ENOBUFS)
            return 0;
        if (r < 0) {
            finish(TCPC_BROKEN, r);
            return 1;
        }
        sent += r;
        if (sent < out_n)
            return 1;
        phase = P_RECV;
    }
    r = sl_Recv(sd, buf->in + got, (_i16)(stop_n - got), 0);
    if (r == SL_ERROR_BSD_EAGAIN)
        return 0;
    if (r <= 0) {                       /* closed by the peer, or broken */
        finish(got || !r ? TCPC_DONE : TCPC_BROKEN, r < 0 ? r : 0);
        return 1;
    }
    for (int i = got; i < got + r && stop_lf; i++)
        if (buf->in[i] == '\n')
            stop_lf = 2;                /* a line's end came */
    got += r;
    if (got >= stop_n || stop_lf == 2)
        finish(TCPC_DONE, 0);
    return 1;
}

void tcp_client_lost(void)
{
    sd = -1;                            /* the module stopped: its sockets with it */
    if (phase != P_IDLE)
        finish(TCPC_BROKEN, 0);
}
