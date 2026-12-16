/* MQTT 3.1.1 packets for a client that only publishes: see mqtt_pkt.h */
#include "mqtt_pkt.h"
#include "lib.h"

int mqtt_length(uint8_t *out, uint32_t v)
{
    int n = 0;

    if (v > 268435455u)
        return -1;
    do {                                /* 2.2.3: seven bits a byte, low first, bit 7 "more" */
        uint8_t b = v & 0x7F;

        v >>= 7;
        out[n++] = (uint8_t)(b | (v ? 0x80 : 0));
    } while (v);
    return n;
}

/* a packet's fixed header (@type_flags, the Remaining Length @rest) and room for
 * @rest more: the header's length, or -1 */
static int head(uint8_t *out, int size, uint8_t type_flags, uint32_t rest)
{
    uint8_t len[4];
    int k = mqtt_length(len, rest);

    if (k < 0 || (uint32_t)size < 1u + (uint32_t)k + rest)
        return -1;
    out[0] = type_flags;
    memcpy(out + 1, len, (unsigned)k);
    return 1 + k;
}

/* 1.5.3: a two-byte length (MSB first), then the bytes */
static int put_str(uint8_t *out, const void *s, uint32_t n)
{
    out[0] = (uint8_t)(n >> 8);
    out[1] = (uint8_t)n;
    memcpy(out + 2, s, n);
    return 2 + (int)n;
}

int mqtt_connect(uint8_t *out, int size, const char *client_id, const char *user, const char *pass,
                 uint16_t keepalive_s)
{
    uint32_t id_n = strlen(client_id), user_n = user ? strlen(user) : 0, pass_n = pass ? strlen(pass) : 0, rest;
    uint8_t flags = 0x02;               /* 3.1.2.4: clean session */
    int k;

    if (id_n > 65535 || user_n > 65535 || pass_n > 65535 || (pass_n && !user_n))
        return -1;
    rest = 10 + 2 + id_n;               /* 3.1.2: the variable header is 10 bytes */
    if (user_n) {
        flags |= 0x80;
        rest += 2 + user_n;
    }
    if (pass_n) {
        flags |= 0x40;
        rest += 2 + pass_n;
    }
    if ((k = head(out, size, 0x10, rest)) < 0)
        return -1;
    k += put_str(out + k, "MQTT", 4);   /* 3.1.2.1 */
    out[k++] = 4;                       /* 3.1.2.2: level 4, 3.1.1 */
    out[k++] = flags;
    out[k++] = (uint8_t)(keepalive_s >> 8);
    out[k++] = (uint8_t)keepalive_s;
    k += put_str(out + k, client_id, id_n);     /* 3.1.3: id, (no will), user, password */
    if (user_n)
        k += put_str(out + k, user, user_n);
    if (pass_n)
        k += put_str(out + k, pass, pass_n);
    return k;
}

int mqtt_publish(uint8_t *out, int size, const char *topic, const void *msg, int n, int retain)
{
    uint32_t topic_n = strlen(topic);
    int k;

    if (topic_n > 65535 || n < 0)
        return -1;
    /* 3.3.1: DUP 0, QoS 0 (so no packet identifier, 3.3.2.2), RETAIN as asked */
    if ((k = head(out, size, (uint8_t)(0x30 | (retain ? 1 : 0)), 2 + topic_n + (uint32_t)n)) < 0)
        return -1;
    k += put_str(out + k, topic, topic_n);
    memcpy(out + k, msg, (unsigned)n);
    return k + n;
}

int mqtt_disconnect(uint8_t *out, int size)
{
    return head(out, size, 0xE0, 0) < 0 ? -1 : 2;      /* 3.14 */
}

int mqtt_connack(const uint8_t *in, int n)
{
    if (n >= 1 && in[0] != 0x20)
        return -2;                      /* 3.2.1: type 2, flags 0 */
    if (n >= 2 && in[1] != 2)
        return -2;
    if (n >= 3 && (in[2] & 0xFE))
        return -2;                      /* 3.2.2.1: bits 7-1 reserved */
    return n >= 4 ? in[3] : -1;
}

const char *mqtt_connack_name(int rc)
{
    static const char *const names[6] = {       /* 3.2.2.3 */
        "accepted", "protocol version refused", "client id refused", "server unavailable",
        "bad user name or password", "not authorized",
    };

    return rc >= 0 && rc < 6 ? names[rc] : "unknown answer";
}
