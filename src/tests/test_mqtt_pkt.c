/* mqtt_pkt.c: the Remaining Length (the standard's table 2.4), CONNECT,
 * PUBLISH and DISCONNECT byte for byte, sizes, and CONNACK */
#include "host.h"
#include "../app/mqtt_pkt.c"

static uint8_t out[300];

static int same(const uint8_t *a, const uint8_t *b, int n)
{
    return !memcmp(a, b, (unsigned)n);
}

static void test_length(void)
{
    static const struct { uint32_t v; int n; uint8_t b[4]; } t[] = {
        { 0, 1, { 0x00 } }, { 127, 1, { 0x7F } }, { 128, 2, { 0x80, 0x01 } }, { 16383, 2, { 0xFF, 0x7F } },
        { 16384, 3, { 0x80, 0x80, 0x01 } }, { 2097151, 3, { 0xFF, 0xFF, 0x7F } },
        { 2097152, 4, { 0x80, 0x80, 0x80, 0x01 } }, { 268435455, 4, { 0xFF, 0xFF, 0xFF, 0x7F } },
    };
    uint8_t b[4];

    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        CHECK_EQ(mqtt_length(b, t[i].v), t[i].n);
        CHECK(same(b, t[i].b, t[i].n));
    }
    CHECK_EQ(mqtt_length(b, 268435456), -1);
}

static void test_connect(void)
{
    static const uint8_t plain[] = { 0x10, 0x0E, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x02, 0x00, 0x1E,
                                     0x00, 0x02, 'c', '1' };
    static const uint8_t auth[] = { 0x10, 0x15, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0xC2, 0x00, 0x3C,
                                    0x00, 0x02, 'c', '1', 0x00, 0x01, 'u', 0x00, 0x02, 'p', 'w' };
    static const uint8_t user_only[] = { 0x10, 0x11, 0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04, 0x82, 0x00, 0x00,
                                         0x00, 0x02, 'c', '1', 0x00, 0x01, 'u' };

    CHECK_EQ(mqtt_connect(out, sizeof out, "c1", 0, 0, 30), (int)sizeof plain);
    CHECK(same(out, plain, sizeof plain));
    CHECK_EQ(mqtt_connect(out, sizeof out, "c1", "", "", 30), (int)sizeof plain);
    CHECK(same(out, plain, sizeof plain));
    CHECK_EQ(mqtt_connect(out, sizeof out, "c1", "u", "pw", 60), (int)sizeof auth);
    CHECK(same(out, auth, sizeof auth));
    CHECK_EQ(mqtt_connect(out, sizeof out, "c1", "u", 0, 0), (int)sizeof user_only);
    CHECK(same(out, user_only, sizeof user_only));
    CHECK_EQ(mqtt_connect(out, sizeof out, "c1", 0, "pw", 30), -1);    /* a password needs a user */
    CHECK_EQ(mqtt_connect(out, sizeof plain, "c1", 0, 0, 30), (int)sizeof plain);
    CHECK_EQ(mqtt_connect(out, sizeof plain - 1, "c1", 0, 0, 30), -1);
}

static void test_publish(void)
{
    static const uint8_t on[] = { 0x30, 0x07, 0x00, 0x03, 'a', '/', 'b', 'O', 'N' };
    static const uint8_t kept[] = { 0x31, 0x05, 0x00, 0x03, 'a', '/', 'b' };
    static char big[200];
    int n;

    CHECK_EQ(mqtt_publish(out, sizeof out, "a/b", "ON", 2, 0), (int)sizeof on);
    CHECK(same(out, on, sizeof on));
    CHECK_EQ(mqtt_publish(out, sizeof out, "a/b", "", 0, 1), (int)sizeof kept);
    CHECK(same(out, kept, sizeof kept));
    CHECK_EQ(mqtt_publish(out, sizeof on - 1, "a/b", "ON", 2, 0), -1);
    /* a Remaining Length of two bytes: 2 + 3 + 200 = 205 */
    memset(big, 'x', sizeof big);
    n = mqtt_publish(out, sizeof out, "a/b", big, sizeof big, 0);
    CHECK_EQ(n, 3 + 205);
    CHECK_EQ(out[1], 0x80 | (205 & 0x7F));
    CHECK_EQ(out[2], 1);
    CHECK_EQ(out[3], 0);
    CHECK_EQ(out[4], 3);
    CHECK_EQ(out[n - 1], 'x');
}

static void test_disconnect_connack(void)
{
    static const uint8_t ok[] = { 0x20, 0x02, 0x00, 0x00 };
    static const uint8_t bad_auth[] = { 0x20, 0x02, 0x00, 0x04 };
    static const uint8_t present[] = { 0x20, 0x02, 0x01, 0x00 };
    static const uint8_t publish[] = { 0x30, 0x02, 0x00, 0x00 };
    static const uint8_t reserved[] = { 0x20, 0x02, 0x02, 0x00 };

    CHECK_EQ(mqtt_disconnect(out, sizeof out), 2);
    CHECK_EQ(out[0], 0xE0);
    CHECK_EQ(out[1], 0x00);
    CHECK_EQ(mqtt_disconnect(out, 1), -1);
    CHECK_EQ(mqtt_connack(ok, 4), 0);
    CHECK_EQ(mqtt_connack(ok, 3), -1);
    CHECK_EQ(mqtt_connack(ok, 0), -1);
    CHECK_EQ(mqtt_connack(bad_auth, 4), 4);
    CHECK_EQ(mqtt_connack(present, 4), 0);
    CHECK_EQ(mqtt_connack(publish, 4), -2);
    CHECK_EQ(mqtt_connack(publish, 1), -2);
    CHECK_EQ(mqtt_connack(reserved, 4), -2);
    CHECK_STR(mqtt_connack_name(0), "accepted");
    CHECK_STR(mqtt_connack_name(4), "bad user name or password");
    CHECK_STR(mqtt_connack_name(5), "not authorized");
    CHECK_STR(mqtt_connack_name(9), "unknown answer");
}

int main(void)
{
    test_length();
    test_connect();
    test_publish();
    test_disconnect_connack();
    return check_done("test_mqtt_pkt");
}
