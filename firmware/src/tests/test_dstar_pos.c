/* D-STAR positions over the air: a transmission built bit by bit (bit
 * sync, frame sync, the radio header, voice frames whose slow data carries
 * GPS-A / D-PRS and NMEA lines in 0x3X blocks, the data sync every 21st,
 * the end pattern), GMSK modulated as dstar.c sends (txmod), received by
 * the mode dv_dstar as the voc task runs it: demodulator, dstar_core.c,
 * dstar.c and dprs.c, into dstar.h's ring. Frames lost on the way (as a
 * network loses them, or a fade), slow data hit by bit errors, and a
 * receiver that comes in late. Also the ring itself. The modes are linked
 * as on the radio (Makefile, TEST_SRC_dstar_pos). */
#include <stdio.h>
#include "host.h"
#include "lib.h"
#include "modes.h"
#include "dstar.h"
#include "dstar_core.h"
#include "txmod.h"
#include "settings.h"
#include "call_rx.h"
#include "../app/dv_set.h"

struct dv_rx_seen dv_rx_seen;

void settings_get(struct settings *s)
{
    memset(s, 0, sizeof *s);
    memcpy(s->my_call, "N0CALL", 7);
}

int call_rx_post(int type, const uint8_t *p, int n)
{
    return 0;
}

int dv_sql_open(int dsql, const char *ur, const char *my, int flag1)
{
    return 1;
}

void dv_set_read(int *dsql, char my[16])
{
    *dsql = 0;
    memset(my, 0, 16);
}

/* ---- the transmission, a bit a byte */

#define MAX_BITS 60000
static uint8_t bits[MAX_BITS];
static int nb, bi;

/* JARL STD 7.0: the slow data's scrambler (its first 24 bits) and the data sync as sent */
static const uint8_t PN[3] = { 0x70, 0x4F, 0x93 };
static const uint8_t DATA_SYNC[3] = { 0x55, 0x2D, 0x16 };
static const uint8_t AMBE[9] = { 0x4E, 0x21, 0x9A, 0x07, 0xB3, 0x55, 0x10, 0xC8, 0x6D };

static void lead(int n)
{
    for (int i = 0; i < n; i++)
        bits[nb++] = (uint8_t)!(i & 1);         /* 1010... */
}

static void header(const char *my1)
{
    uint8_t h[DSTAR_HEADER_BYTES];

    dstar_header_make(h, my1, "705", "CQCQCQ", "DIRECT", "DIRECT");
    memcpy(&bits[nb], dstar_frame_sync, DSTAR_SYNC_BITS);
    nb += DSTAR_SYNC_BITS;
    dstar_header_encode(h, &bits[nb]);
    nb += DSTAR_HEADER_BITS;
}

/* frames of slow data carrying @text: 10 blocks of up to 5 characters a
 * superframe (in the odd superframes the first block is a message part,
 * as a radio sends both: 50 and 45 characters); frame k (counted from 0, the first after the
 * header) left out if @drop says so; @flip: a bit of the slow data of
 * that frame turned over (-1 none). Frames of filler follow until @min
 * frames are out. */
static void frames(const char *text, int (*drop)(int k), int flip, int min)
{
    int len = (int)strlen(text), at = 0;
    uint8_t blk[6];

    for (int k = 0; at < len || k < min || k % 21; k++) {
        uint8_t f[12];
        int n = k % 21;

        memcpy(f, AMBE, 9);
        if (n == 0) {
            memcpy(&f[9], DATA_SYNC, 3);
        } else {
            if (n % 2 == 1) {           /* a block's first frame: the block filled */
                memset(blk, 0x66, sizeof blk);
                if ((k / 21) % 2 && n == 1) {
                    memcpy(blk, "\x40" "ABCDE", 6);
                } else if (at < len) {
                    int m = len - at < 5 ? len - at : 5;

                    blk[0] = (uint8_t)(0x30 | m);
                    memcpy(&blk[1], &text[at], (unsigned)m);
                    at += m;
                }
            }
            for (int i = 0; i < 3; i++)
                f[9 + i] = blk[(n % 2 ? 0 : 3) + i] ^ PN[i];
        }
        if (k == flip)
            f[11] ^= 0x01;
        if (!drop || !drop(k)) {
            dstar_bits_of(f, 12, &bits[nb]);
            nb += DSTAR_FRAME_BITS;
        }
        if (nb > MAX_BITS - 2000)
            break;
    }
}

static void end(void)
{
    memcpy(&bits[nb], dstar_end_pattern, DSTAR_END_BITS);
    nb += DSTAR_END_BITS;
    lead(64);
}

static float next_bit(void)
{
    return bi < nb ? (bits[bi++] ? 1.0f : -1.0f) : 0.0f;
}

/* the transmission into the receiver, as the discriminator gives it */
static void send(void)
{
    static int16_t air[256];
    struct txmod m;
    int total = (nb + 16) * (LINK_RATE / 4800);

    txmod_gmsk(&m, LINK_RATE, 4800, 0.5f, 1200.0f);
    bi = 0;
    for (int i = 0; i < total; i += 256) {
        int n = total - i < 256 ? total - i : 256;

        for (int j = 0; j < n; j++)
            air[j] = (int16_t)(txmod_sample(&m, next_bit) * LINK_DISC_PER_HZ);
        dv_dstar.rx_samples(air, n);
    }
    nb = 0;
}

/* the positions put in since @from: their count; the last in *p */
static int got(uint32_t from, struct dprs_pos *p)
{
    uint32_t seq = dstar_pos_seq();

    if (seq != from)
        CHECK_EQ(dstar_pos_get(seq - 1, p), 0);
    return (int)(seq - from);
}

static int drop_none(int k)
{
    return 0;
}

static int lost_from, lost_n;
static int drop_some(int k)
{
    return k >= lost_from && k < lost_from + lost_n;
}

static void gpsa(char *out, int size, const char *body)
{
    char b[DPRS_LINE + 2];
    int n = (int)strlen(body);

    memcpy(b, body, (unsigned)n);
    b[n] = '\r';
    snprintf(out, (size_t)size, "$$CRC%04X,%s\r", dprs_crc(b, n + 1), body);
}

int main(void)
{
    static const char ae5pl[] = "$$CRCCE3E,AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/\r";
    char a[DPRS_LINE + 16], b[DPRS_LINE + 16], c[DPRS_LINE + 16], text[600];
    struct dprs_pos p;
    uint32_t s0;

    dv_dstar.rx_start();

    /* one line, the header's call: on the map as the header names it */
    s0 = dstar_pos_seq();
    lead(64);
    header("AE5PL  T");
    frames(ae5pl, drop_none, -1, 42);
    end();
    send();
    CHECK_EQ(got(s0, &p), 1);
    CHECK_STR(p.call, "AE5PL");
    CHECK_EQ(p.lat_e6, 33039833);
    CHECK_EQ(p.lon_e6, -96744333);
    CHECK_EQ(p.kind, DPRS_GPSA);
    printf("dstar_pos: one line: %s %ld %ld\n", p.call, (long)p.lat_e6, (long)p.lon_e6);

    /* three different places in a row, each heard */
    gpsa(a, sizeof a, "N0CALL-7>API705,DSTAR*:!4130.00N/07230.00W>");
    gpsa(b, sizeof b, "N0CALL-7>API705,DSTAR*:!4131.00N/07231.00W>");
    gpsa(c, sizeof c, "N0CALL-7>API705,DSTAR*:!4132.00N/07232.00W>");
    snprintf(text, sizeof text, "%s%s%s", a, b, c);
    s0 = dstar_pos_seq();
    lead(64);
    header("N0CALL");
    frames(text, drop_none, -1, 0);
    end();
    send();
    CHECK_EQ(got(s0, &p), 3);
    CHECK_EQ(p.lat_e6, 41533333);

    /* frames lost in the middle of the second line (four, then the data
     * sync comes early): it is not taken, the first and third are, and no
     * place is made up */
    {
        uint32_t seq;
        int ok = 1;

        s0 = dstar_pos_seq();
        lead(64);
        header("N0CALL");
        lost_from = 30;                 /* the second line: frames 26 to 46 */
        lost_n = 4;
        frames(text, drop_some, -1, 0);
        end();
        send();
        seq = dstar_pos_seq();
        CHECK_EQ(seq - s0, 2);
        for (uint32_t i = s0; i != seq; i++) {
            ok &= !dstar_pos_get(i, &p);
            ok &= p.lat_e6 == 41500000 || p.lat_e6 == 41533333;
        }
        CHECK(ok);
        CHECK(dstar_dprs()->gaps > 0);
        printf("dstar_pos: frames 30-33 lost: %lu of 3 lines taken, gaps %lu\n", (unsigned long)(seq - s0),
               (unsigned long)dstar_dprs()->gaps);
    }

    /* a bit of the slow data wrong (no FEC there): the CRC refuses that
     * line, never a wrong place */
    {
        uint32_t crc_bad = dstar_dprs()->crc_bad, seq;
        int ok = 1;

        s0 = dstar_pos_seq();
        lead(64);
        header("N0CALL");
        frames(text, drop_none, 30, 0);
        end();
        send();
        seq = dstar_pos_seq();
        CHECK_EQ(seq - s0, 2);
        CHECK_EQ(dstar_dprs()->crc_bad, crc_bad + 1);
        for (uint32_t i = s0; i != seq; i++) {
            ok &= !dstar_pos_get(i, &p);
            ok &= p.lat_e6 == 41500000 || p.lat_e6 == 41533333;
        }
        CHECK(ok);
    }

    /* GPS mode, NMEA: named by the header */
    {
        static const char gps[] =
            "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r"
            "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r"
            "N0CALL A,HELLO FROM N0CALL    \r";

        s0 = dstar_pos_seq();
        lead(64);
        header("W1AW");
        frames(gps, drop_none, -1, 0);
        end();
        send();
        CHECK_EQ(got(s0, &p), 1);       /* GGA and RMC give the same place: one */
        CHECK_STR(p.call, "W1AW");
        CHECK_EQ(p.kind, DPRS_NMEA);
        CHECK_EQ(p.lat_e6, 48117300);
    }

    /* the receiver comes in late (no header): it waits for a data sync,
     * the line it came in on is dropped, the next is named by its own
     * call */
    {
        static char t2[1200];

        snprintf(t2, sizeof t2, "%s%s%s%s", a, a, a, c);
        s0 = dstar_pos_seq();
        lead(64);
        header("N0CALL");
        frames(t2, drop_none, -1, 0);
        end();
        /* the lead and header and the first 30 frames cut off, then the bit sync back in front */
        {
            int cut = 64 + DSTAR_SYNC_BITS + DSTAR_HEADER_BITS + 30 * DSTAR_FRAME_BITS;

            memmove(&bits[64], &bits[cut], (size_t)(nb - cut));
            nb -= cut - 64;
        }
        send();
        CHECK(got(s0, &p) >= 1);
        CHECK_STR(p.call, "N0CALL");    /* "N0CALL-7", its SSID cut */
        CHECK_EQ(p.lat_e6, 41533333);
    }

    /* ---- the ring */
    dstar_pos_clear();
    CHECK_EQ(dstar_pos_seq(), 0);
    CHECK_EQ(dstar_pos_get(0, &p), -1);
    CHECK_EQ(dstar_pos_text("", ae5pl), 1);
    CHECK_EQ(dstar_pos_seq(), 1);
    CHECK_EQ(dstar_pos_get(0, &p), 0);
    CHECK_STR(p.call, "AE5PL");
    CHECK_EQ(dstar_pos_get(1, &p), -1);         /* not there yet */
    CHECK_EQ(dstar_pos_text("", ae5pl), 1);     /* the same again: not a new entry */
    CHECK_EQ(dstar_pos_seq(), 1);
    CHECK_EQ(dstar_pos_text("K1ABC", ae5pl), 1);        /* another call there: one */
    CHECK_EQ(dstar_pos_seq(), 2);
    for (int i = 0; i < DSTAR_POS_N + 3; i++) {
        char body[80], line[DPRS_LINE + 16];

        snprintf(body, sizeof body, "N0CALL-7>API705,DSTAR*:!41%02d.00N/07230.00W>", i);
        gpsa(line, sizeof line, body);
        CHECK_EQ(dstar_pos_text("", line), 1);
    }
    CHECK_EQ(dstar_pos_seq(), DSTAR_POS_N + 5);
    /* the oldest are gone; of those kept the newest whole; the newest one
     * (its count less than DSTAR_POS_N old) is good, the oldest kept one
     * refused (it may be being written) */
    CHECK_EQ(dstar_pos_get(0, &p), -1);
    CHECK_EQ(dstar_pos_get(dstar_pos_seq() - DSTAR_POS_N, &p), -1);
    CHECK_EQ(dstar_pos_get(dstar_pos_seq() - DSTAR_POS_N + 1, &p), 0);
    CHECK_EQ(dstar_pos_get(dstar_pos_seq() - 1, &p), 0);
    CHECK_EQ(p.lat_e6, 41000000 + ((DSTAR_POS_N + 2) * 100000 + 3) / 6);
    /* lines with no CRC or a wrong one, and text: none */
    CHECK_EQ(dstar_pos_text("", "!3302.39N/09644.66W>\nhello\n$$CRC0000,AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/"), 0);

    return check_done("dstar_pos");
}
