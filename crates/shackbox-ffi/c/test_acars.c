/* Host check of the ACARS C interface the way the ShackBox firmware would
 * call it: build a block's MSK audio here (from the format, not with the
 * library), push it in 20 ms pieces and take the message; then the same
 * with a wrong BCS, which must come out marked failed. The struct layout
 * is checked against what the Rust side expects.
 *   make -C crates/shackbox-ffi/c test_acars && ./test_acars */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "shackbox_acars.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int16_t audio[12000 * 2];
static int alen;
static double ph;
static int last = 1;

static uint8_t par(uint8_t c)
{
    int ones = 0;
    for (int k = 0; k < 7; k++) ones += (c >> k) & 1;
    return (uint8_t)((c & 0x7f) | ((ones % 2 == 0) ? 0x80 : 0));
}

static void send_char(uint8_t c)
{
    for (int k = 0; k < 8; k++) {
        int b = (c >> k) & 1;
        double f = (b == last) ? 2400.0 : 1200.0;
        last = b;
        for (int s = 0; s < 5; s++) {
            audio[alen++] = (int16_t)(7000.0 * sin(ph));
            ph += 2.0 * M_PI * f / 12000.0;
        }
    }
}

/* CRC-16, reflected 0x8408, start 0 (written here from the description). */
static uint16_t bcs(const uint8_t *d, int n)
{
    uint16_t c = 0;
    for (int i = 0; i < n; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = (c & 1) ? (uint16_t)((c >> 1) ^ 0x8408) : (uint16_t)(c >> 1);
    }
    return c;
}

static void make_block(const char *body, int bad)
{
    uint8_t raw[300];
    int n = (int)strlen(body);
    for (int i = 0; i < n; i++) raw[i] = par((uint8_t)body[i]);
    uint16_t c = bcs(raw, n) ^ (bad ? 0x4000 : 0);
    alen = 0;
    for (int i = 0; i < 600; i++) audio[alen++] = 0;
    for (int i = 0; i < 16; i++) send_char(0xff);
    const uint8_t sync[5] = {'+', '*', 0x16, 0x16, 0x01};
    for (int i = 0; i < 5; i++) send_char(par(sync[i]));
    for (int i = 0; i < n; i++) send_char(raw[i]);
    send_char((uint8_t)(c & 0xff));
    send_char((uint8_t)(c >> 8));
    send_char(par(0x7f));
    send_char(0xff);
    for (int i = 0; i < 600; i++) audio[alen++] = 0;
}

static void push_all(void)
{
    for (int i = 0; i < alen; i += 240) sbx_acars_push(audio + i, alen - i < 240 ? alen - i : 240);
}

int main(void)
{
    if (sizeof(struct sbx_acars_msg) != 60 || offsetof(struct sbx_acars_msg, mode) != 32
        || offsetof(struct sbx_acars_msg, text_len) != 42 || offsetof(struct sbx_acars_msg, lat_mdeg) != 48
        || offsetof(struct sbx_acars_msg, seq) != 56 || sizeof(struct sbx_acars_counts) != 28) {
        printf("FAIL: struct layout\n");
        return 1;
    }
    if (sbx_acars_init(16000) != -1 || sbx_acars_init(12000)) return 2;

    make_block("2.N123AB\x15H13\x02M01ADL1234POSN43312W123174,350\x03", 0);
    push_all();
    struct sbx_acars_msg m;
    char text[SBX_ACARS_TEXT_MAX + 1];
    if (sbx_acars_take(&m, text, sizeof text) != 1 || strcmp(m.reg, "N123AB") || strcmp(m.addr, ".N123AB")
        || strcmp(m.flight, "DL1234") || strcmp(m.msg_no, "M01A") || m.label[0] != 'H' || m.label[1] != '1'
        || m.block_id != '3' || !m.bcs_ok || !m.complete || !m.has_pos || m.lat_mdeg != 43312
        || m.lon_mdeg != -123174 || strncmp(text + m.pos_at, "N43312W123174", 13)
        || strcmp(text, "M01ADL1234POSN43312W123174,350")) {
        printf("FAIL: good block: reg %s flight %s bcs %d text %s\n", m.reg, m.flight, m.bcs_ok, text);
        return 3;
    }

    make_block("2.N123AB\x15H14\x02M02ADL1234WRONG CHECK\x03", 1);
    push_all();
    if (sbx_acars_take(&m, text, sizeof text) != 1 || m.bcs_ok || strcmp(text, "M02ADL1234WRONG CHECK")) {
        printf("FAIL: a wrong BCS must be marked failed (bcs_ok %d)\n", m.bcs_ok);
        return 4;
    }
    struct sbx_acars_counts c;
    sbx_acars_counts(&c);
    if (sbx_acars_take(&m, text, sizeof text) != 0 || c.good != 1 || c.failed != 1 || c.msgs_lost) {
        printf("FAIL: counts good %u failed %u lost %u\n", c.good, c.failed, c.msgs_lost);
        return 5;
    }
    printf("PASS acars: N123AB DL1234 H1 with its position (43312,-123174 mdeg, unconfirmed scaling); wrong BCS reported failed\n");
    return 0;
}
