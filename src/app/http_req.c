/* The smallest HTTP/1.1 client's text: see http_req.h */
#include "http_req.h"
#include "lib.h"

static int clean(const char *s)
{
    for (; *s; s++)
        if ((unsigned char)*s < 0x20 || *s == 0x7F)
            return 0;
    return 1;
}

int http_req_build(char *out, int size, int post, const char *host, uint16_t port, const char *path,
                   const char *body)
{
    char at[8] = "";
    int n;

    if (!body || !post)
        body = "";
    if (!clean(path) || !clean(host) || !clean(body))
        return -1;                      /* nothing that could end a line early */
    if (port != 80)
        format(at, sizeof at, ":%u", (unsigned)port);
    n = format(out, size, "%s %s%s HTTP/1.1\r\nHost: %s%s\r\nUser-Agent: Open705\r\nConnection: close\r\n",
               post ? "POST" : "GET", *path == '/' ? "" : "/", path, host, at);
    if (n >= size)
        return -1;
    if (post) {
        int json = body[0] == '{' || body[0] == '[';

        n += format(out + n, size - n, "Content-Type: %s\r\nContent-Length: %u\r\n",
                    json ? "application/json" : "text/plain", (unsigned)strlen(body));
        if (n >= size)
            return -1;
    }
    n += format(out + n, size - n, "\r\n%s", body);
    return n < size ? n : -1;
}

int http_req_status(const char *in, int n)
{
    int v = 0;

    if (n < 12 || memcmp(in, "HTTP/1.", 7) || in[7] < '0' || in[7] > '9' || in[8] != ' ')
        return -1;
    for (int i = 9; i < 12; i++) {
        if (in[i] < '0' || in[i] > '9')
            return -1;
        v = v * 10 + in[i] - '0';
    }
    return v >= 100 && v <= 599 ? v : -1;
}
