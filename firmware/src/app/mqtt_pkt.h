/* MQTT 3.1.1 packets for a client that only publishes (mqtt_pkt.c),
 * written from the OASIS standard (mqtt-v3.1.1, 2014): CONNECT (clean
 * session, an optional user name and password, no will), PUBLISH at QoS 0,
 * DISCONNECT, and the broker's CONNACK read. Pure C.
 *
 * A session: CONNECT, PUBLISH, DISCONNECT sent at once (3.1.4: a client
 * may send before the CONNACK comes; a broker that refuses the CONNECT
 * closes the connection without acting on the rest), then the CONNACK
 * read for the result. QoS 0: nothing confirms the PUBLISH itself. */
#ifndef MQTT_PKT_H
#define MQTT_PKT_H

#include <stdint.h>

#define MQTT_PORT 1883

/* each into @out (@size bytes): its length, or -1 if it does not fit or a
 * string is longer than 65535 bytes. @user and @pass may be 0 or "" (none;
 * a password needs a user name, 3.1.2.9). */
int mqtt_connect(uint8_t *out, int size, const char *client_id, const char *user, const char *pass,
                 uint16_t keepalive_s);
int mqtt_publish(uint8_t *out, int size, const char *topic, const void *msg, int n, int retain);
int mqtt_disconnect(uint8_t *out, int size);
/* the Remaining Length @v (up to 268435455) into @out (4 bytes): 1..4 bytes, or -1 */
int mqtt_length(uint8_t *out, uint32_t v);

/* the first @n bytes from the broker: the CONNACK's return code 0..255 (0
 * accepted), -1 not all of it yet, -2 not a CONNACK */
int mqtt_connack(const uint8_t *in, int n);
const char *mqtt_connack_name(int rc);  /* "accepted", "bad user name or password", ... */

#endif
