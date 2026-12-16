/* The smallest HTTP/1.1 client's text (http_req.c), from RFC 7230/7231:
 * one GET or POST, "Connection: close", and the status code of the answer.
 * Plain HTTP only: no TLS on this radio, so meant for the LAN. Pure C. */
#ifndef HTTP_REQ_H
#define HTTP_REQ_H

#include <stdint.h>

/* the request into @out (@size bytes, NUL-terminated): its length, or -1
 * if it did not fit or @path or @body hold a control character. @path as
 * a URL has it after HOST[:PORT] ("", "/...", or "?..."); @host:@port
 * goes in Host: (the port left out when 80). POST sends @body (may be
 * "") as application/json when it starts with { or [, else text/plain. */
int http_req_build(char *out, int size, int post, const char *host, uint16_t port, const char *path,
                   const char *body);
/* the status code in the first @n bytes of an answer ("HTTP/1.x NNN ..."):
 * 100..599, or -1 (not that, or not all of it yet) */
int http_req_status(const char *in, int n);

#endif
