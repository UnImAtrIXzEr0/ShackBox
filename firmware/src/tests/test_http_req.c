/* http_req.c: GET and POST requests as sent, sizes, refusals, and the
 * answer's status line */
#include "host.h"
#include "../app/http_req.c"

static char out[512];

static void test_get(void)
{
    int n = http_req_build(out, sizeof out, 0, "192.168.1.20", 80, "/relay/0?turn=on", "ignored");

    CHECK_STR(out, "GET /relay/0?turn=on HTTP/1.1\r\nHost: 192.168.1.20\r\nUser-Agent: Open705\r\n"
                   "Connection: close\r\n\r\n");
    CHECK_EQ(n, (int)strlen(out));
    http_req_build(out, sizeof out, 0, "10.0.0.7", 8080, "", 0);
    CHECK_STR(out, "GET / HTTP/1.1\r\nHost: 10.0.0.7:8080\r\nUser-Agent: Open705\r\nConnection: close\r\n\r\n");
    http_req_build(out, sizeof out, 0, "10.0.0.7", 80, "?cmnd=Power%20On", 0);
    CHECK_STR(out, "GET /?cmnd=Power%20On HTTP/1.1\r\nHost: 10.0.0.7\r\nUser-Agent: Open705\r\n"
                   "Connection: close\r\n\r\n");
}

static void test_post(void)
{
    int n = http_req_build(out, sizeof out, 1, "192.168.1.10", 8123, "/api/webhook/abc", "{\"on\":1}");

    CHECK_STR(out, "POST /api/webhook/abc HTTP/1.1\r\nHost: 192.168.1.10:8123\r\nUser-Agent: Open705\r\n"
                   "Connection: close\r\nContent-Type: application/json\r\nContent-Length: 8\r\n\r\n{\"on\":1}");
    CHECK_EQ(n, (int)strlen(out));
    http_req_build(out, sizeof out, 1, "hub.lan", 80, "/x", "");
    CHECK_STR(out, "POST /x HTTP/1.1\r\nHost: hub.lan\r\nUser-Agent: Open705\r\nConnection: close\r\n"
                   "Content-Type: text/plain\r\nContent-Length: 0\r\n\r\n");
    http_req_build(out, sizeof out, 1, "hub.lan", 80, "/x", "state=on");
    CHECK_STR(out, "POST /x HTTP/1.1\r\nHost: hub.lan\r\nUser-Agent: Open705\r\nConnection: close\r\n"
                   "Content-Type: text/plain\r\nContent-Length: 8\r\n\r\nstate=on");
}

static void test_limits(void)
{
    char small[64];

    CHECK_EQ(http_req_build(small, sizeof small, 0, "192.168.1.20", 80, "/a-path-that-is-long-enough", 0), -1);
    CHECK_EQ(http_req_build(small, 30, 1, "h", 80, "/", "{}"), -1);
    /* exactly full: the NUL takes the last byte */
    {
        int need = http_req_build(out, sizeof out, 0, "h", 80, "/", 0);

        CHECK_EQ(http_req_build(small, need + 1, 0, "h", 80, "/", 0), need);
        CHECK_EQ(http_req_build(small, need, 0, "h", 80, "/", 0), -1);
    }
    CHECK_EQ(http_req_build(out, sizeof out, 0, "h", 80, "/a\r\nX: y", 0), -1);
    CHECK_EQ(http_req_build(out, sizeof out, 1, "h", 80, "/", "a\nb"), -1);
}

static void test_status(void)
{
    CHECK_EQ(http_req_status("HTTP/1.1 200 OK\r\n", 17), 200);
    CHECK_EQ(http_req_status("HTTP/1.0 404 Not Found\r\n", 24), 404);
    CHECK_EQ(http_req_status("HTTP/1.1 200", 12), 200);
    CHECK_EQ(http_req_status("HTTP/1.1 20", 11), -1);
    CHECK_EQ(http_req_status("HTTP/2 200 OK", 13), -1);
    CHECK_EQ(http_req_status("HTTP/1.1 OK", 11), -1);
    CHECK_EQ(http_req_status("HTTP/1.1 099 x", 14), -1);
    CHECK_EQ(http_req_status("SSH-2.0-x\r\n", 11), -1);
}

int main(void)
{
    test_get();
    test_post();
    test_limits();
    test_status();
    return check_done("test_http_req");
}
