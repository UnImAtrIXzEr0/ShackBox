/* APRS notices (aprs_note.c): frames cut into calls and info; messages to
 * my call (acks and rejects left out, case aside, the {id cut); the mode
 * a frequency is listened in; distances; a frequency offered (the library
 * stood in for: its own tests are shackbox-modes' crates/aprs freq.rs);
 * the same one not repeated; nearby stations; nothing without the memory.
 * Made-up calls (N0CALL, K1ABC) and positions (45 N, 75 W) only. */
#include <stdio.h>
#include <stdlib.h>
#include "rtos.h"
#include "lib.h"
#include "../app/page_mem.c"
#include "settings.h"
#include "gps.h"
#include "aprs_rx.h"
#include "shackbox_aprsfreq.h"

struct gps_state gps;
static struct settings set;

void settings_get(struct settings *s)
{
    *s = set;
}

/* the positions heard (aprs_rx.c's ring), stood in for */
static struct aprs_pos pos[APRS_POS_N];
static uint32_t pos_n;

uint32_t aprs_rx_pos_seq(void)
{
    return pos_n;
}

int aprs_rx_pos(uint32_t i, struct aprs_pos *out)
{
    if (i >= pos_n || pos_n - i > APRS_POS_N)
        return -1;
    *out = pos[i % APRS_POS_N];
    return 0;
}

static void heard_at(const char *call, int32_t lat, int32_t lon)
{
    struct aprs_pos *p = &pos[pos_n++ % APRS_POS_N];

    memset(p, 0, sizeof *p);
    memcpy(p->call, call, strlen(call) + 1);
    p->lat_e6 = lat;
    p->lon_e6 = lon;
}

/* the library's frequency reader, stood in for: "FFF.FFFMHz" anywhere in
 * the info, "Tnnn" a tone after it; "QSY" in front: a QSY message */
static int freq_calls;

int sbx_aprs_freq(const char *dst, const uint8_t *info, int n, struct sbx_aprs_freq *out)
{
    (void)dst;
    freq_calls++;
    for (int i = 0; i + 10 <= n; i++) {
        if (info[i + 3] == '.' && !memcmp(info + i + 7, "MHz", 3)) {
            uint32_t khz = 0;

            for (int k = 0; k < 7; k++)
                if (k != 3)
                    khz = khz * 10 + (uint32_t)(info[i + k] - '0');
            memset(out, 0, sizeof *out);
            out->khz = khz;
            out->source = i >= 3 && !memcmp(info + i - 4, "QSY ", 4) ? SBX_AFREQ_QSY : SBX_AFREQ_COMMENT;
            if (i + 14 <= n && info[i + 11] == 'T') {
                out->tone_kind = 1;
                out->tone = (info[i + 12] - '0') * 1000 + (info[i + 13] - '0') * 100 + (info[i + 14] - '0') * 10;
            }
            if (khz > 144000 && khz < 148000) {
                out->offset_known = 1;
                out->offset_khz = khz < 147000 ? -600 : 600;
            }
            return out->source;
        }
    }
    return 0;
}

#include "../app/aprs_note.c"

static void test_parts(void)
{
    char src[APRS_CALL], dst[APRS_CALL], to[APRS_CALL], text[APRS_NOTE_TEXT];
    const char *f = "K1ABC-9>APRS,WIDE1-1,WIDE2-1:!4500.00N/07500.00W>146.940MHz";
    int info;

    CHECK_EQ(aprs_note_split(f, (int)strlen(f), src, dst, &info), 0);
    CHECK_STR(src, "K1ABC-9");
    CHECK_STR(dst, "APRS");
    CHECK_EQ(f[info], '!');
    CHECK_EQ(aprs_note_split("K1ABC>APRS:", 11, src, dst, &info), 0);
    CHECK_EQ(info, 11);
    CHECK_EQ(aprs_note_split("K1ABC:hello", 11, src, dst, &info), -1);
    CHECK_EQ(aprs_note_split(">APRS:x", 7, src, dst, &info), -1);
    CHECK_EQ(aprs_note_split("K1ABC>APRS", 10, src, dst, &info), -1);
    CHECK_EQ(aprs_note_split("TOOLONGCALL1>APRS:x", 19, src, dst, &info), -1);

    CHECK_EQ(aprs_note_msg(":N0CALL-7 :Hello there{12", 25, to, text, sizeof text), 11);
    CHECK_STR(to, "N0CALL-7");
    CHECK_STR(text, "Hello there");
    CHECK_EQ(aprs_note_msg(":N0CALL   :ack12", 16, to, text, sizeof text), -1);
    CHECK_EQ(aprs_note_msg(":N0CALL   :rej3", 15, to, text, sizeof text), -1);
    CHECK_EQ(aprs_note_msg(":N0CALL   :ack1}AB", 18, to, text, sizeof text), -1);
    CHECK_EQ(aprs_note_msg(":N0CALL   :acknowledged, thanks", 31, to, text, sizeof text), 20);
    CHECK_EQ(aprs_note_msg(":N0CALL   :", 11, to, text, sizeof text), 0);
    CHECK_EQ(aprs_note_msg("!4500.00N", 9, to, text, sizeof text), -1);
    CHECK_EQ(aprs_note_msg(":         :x", 12, to, text, sizeof text), -1);
    CHECK_EQ(aprs_note_msg(":N0CALL   :a\tb", 14, to, text, 3), 2);   /* cut to the room */
    CHECK_STR(text, "a?");
    CHECK(aprs_note_same_call("n0call-7", "N0CALL-7"));
    CHECK(!aprs_note_same_call("N0CALL", "N0CALL-7"));
    CHECK(!aprs_note_same_call("N0CALL-7", "N0CALL"));

    CHECK_EQ(aprs_note_mode(146940, 0), RADIO_FM);
    CHECK_EQ(aprs_note_mode(145670, 1), RADIO_DV);
    CHECK_EQ(aprs_note_mode(29600, 0), RADIO_FM);
    CHECK_EQ(aprs_note_mode(14105, 0), RADIO_USB);
    CHECK_EQ(aprs_note_mode(7040, 0), RADIO_LSB);

    /* distances: a micro-degree north is 0.111 m; east shrinks with the latitude */
    CHECK_EQ(aprs_note_dist_m(45000000, -75000000, 45000000, -75000000), 0);
    CHECK_EQ(aprs_note_dist_m(45000000, -75000000, 45010000, -75000000), 1111);
    CHECK(aprs_note_dist_m(45000000, -75000000, 45000000, -74990000) >= 780 &&
          aprs_note_dist_m(45000000, -75000000, 45000000, -74990000) <= 790);   /* 786 m */
    CHECK(aprs_note_dist_m(0, 0, 0, 10000) >= 1110 && aprs_note_dist_m(0, 0, 0, 10000) <= 1113);
    CHECK_EQ(aprs_note_dist_m(45000000, -75000000, -45000000, 75000000), 1000000000u);

    {
        struct aprs_notice n;
        char t[48];

        memset(&n, 0, sizeof n);
        n.khz = 146940;
        n.offset_known = 1;
        n.offset_khz = -600;
        n.tone_kind = 1;
        n.tone = 1000;
        aprs_note_freq_text(t, sizeof t, &n);
        CHECK_STR(t, "146.940 MHz -0.600 T100.0");
        n.offset_khz = 0;
        n.tone_kind = 2;
        n.tone = 23;
        aprs_note_freq_text(t, sizeof t, &n);
        CHECK_STR(t, "146.940 MHz D023");
        n.tone_kind = 0;
        n.offset_known = 0;
        n.offset_khz = 5000;
        aprs_note_freq_text(t, sizeof t, &n);
        CHECK_STR(t, "146.940 MHz");
    }
}

static void hear(const char *f, uint32_t now)
{
    aprs_note_frame(f, (int)strlen(f));
    aprs_note_poll(now);
}

static void test_notices(void)
{
    struct aprs_notice n;
    size_t used0 = host_heap_used;
    uint32_t seq;

    /* without the memory: nothing kept, nothing read */
    hear("K1ABC>APRS:>146.940MHz T100", 10);
    CHECK_EQ(aprs_note_latest(&n), 0);
    CHECK_EQ(freq_calls, 0);

    aprs_note_begin();
    CHECK(host_heap_used > used0);
    CHECK(host_heap_used - used0 < 1400);

    /* a frequency in a status: offered, with its shift and tone */
    hear("K1ABC>APRS,WIDE2-1:>Net tonight 146.940MHz T100 +", 10);
    seq = aprs_note_latest(&n);
    CHECK_EQ(seq, 1);
    CHECK_EQ(n.kind, AN_FREQ);
    CHECK_STR(n.call, "K1ABC");
    CHECK_EQ(n.khz, 146940);
    CHECK_EQ(n.mode, RADIO_FM);
    CHECK_EQ(n.offset_khz, -600);
    CHECK_EQ(n.tone, 1000);
    CHECK_EQ(n.qsy, 0);
    /* the same again soon: not repeated; later: again */
    hear("K1ABC>APRS:>Net tonight 146.940MHz T100 +", 200);
    CHECK_EQ(aprs_note_latest(&n), 1);
    hear("K1ABC>APRS:>Net tonight 146.940MHz T100 +", 10 + APRS_NOTE_AGAIN_S);
    CHECK_EQ(aprs_note_latest(&n), 2);
    /* another station, the same frequency: its own notice */
    hear("N0CALL-3>APRS:>146.940MHz", 300);
    CHECK_EQ(aprs_note_latest(&n), 3);
    CHECK_STR(n.call, "N0CALL-3");
    /* a QSY message */
    hear("K1ABC>APRS::N0CALL-3 :QSY 147.210MHz{5", 400);
    CHECK_EQ(aprs_note_latest(&n), 4);
    CHECK_EQ(n.qsy, 1);
    CHECK_EQ(n.offset_khz, 600);

    /* a message to my call: shown once; not to me, or no call set: nothing */
    hear("K1ABC>APRS::N0CALL-7 :Hello from the hill{7", 500);
    CHECK_EQ(aprs_note_latest(&n), 4);          /* no call set */
    memcpy(set.ft8_call, "N0CALL-7", 9);
    hear("K1ABC>APRS::N0CALL-7 :Hello from the hill{7", 510);
    CHECK_EQ(aprs_note_latest(&n), 5);
    CHECK_EQ(n.kind, AN_MSG);
    CHECK_STR(n.text, "Hello from the hill");
    hear("K1ABC>APRS::N0CALL-7 :Hello from the hill{7", 540);   /* its retry */
    CHECK_EQ(aprs_note_latest(&n), 5);
    hear("K1ABC>APRS::N0CALL-7 :ack7", 550);
    CHECK_EQ(aprs_note_latest(&n), 5);
    hear("K1ABC>APRS::N0CALL-8 :Hello", 560);
    CHECK_EQ(aprs_note_latest(&n), 5);
    hear("K1ABC>APRS::n0call-7 :again", 570);
    CHECK_EQ(aprs_note_latest(&n), 6);

    /* a frame while one waits: dropped (one is read a poll) */
    aprs_note_frame("K1ABC>APRS:>145.000MHz", 22);
    aprs_note_frame("K1ABC>APRS:>146.000MHz", 22);
    aprs_note_poll(600);
    CHECK_EQ(aprs_note_latest(&n), 7);
    CHECK_EQ(n.khz, 145000);
    aprs_note_poll(601);
    CHECK_EQ(aprs_note_latest(&n), 7);

    /* nearby: a station heard within 5 km, with a GPS fix; once */
    gps.on = gps.fix = 1;
    gps.lat_e6 = 45000000;
    gps.lon_e6 = -75000000;
    heard_at("K1ABC-9", 45020000, -75000000);           /* 2.2 km */
    heard_at("N0CALL-1", 45200000, -75000000);          /* 22 km */
    aprs_note_poll(700);
    CHECK_EQ(aprs_note_latest(&n), 8);
    CHECK_EQ(n.kind, AN_NEAR);
    CHECK_STR(n.call, "K1ABC-9");
    CHECK(n.dist_m >= 2200 && n.dist_m <= 2240);
    heard_at("K1ABC-9", 45021000, -75000000);
    aprs_note_poll(800);
    CHECK_EQ(aprs_note_latest(&n), 8);
    gps.fix = 0;
    heard_at("N0CALL-2", 45000000, -75000000);
    aprs_note_poll(900);
    CHECK_EQ(aprs_note_latest(&n), 8);
    /* many heard between polls: the ring's last APRS_POS_N looked at */
    gps.fix = 1;
    for (int i = 0; i < 3 * APRS_POS_N; i++)
        heard_at("N0CALL-4", 46000000, -75000000);
    aprs_note_poll(1000);
    CHECK_EQ(aprs_note_latest(&n), 8);

    /* the memory back; the last notice still readable */
    aprs_note_end();
    CHECK_EQ(host_heap_used, used0);
    CHECK_EQ(aprs_note_latest(&n), 8);
    aprs_note_end();
    /* no heap: refused, quietly */
    host_heap_largest = 64;
    aprs_note_begin();
    host_heap_largest = (size_t)-1;
    CHECK_EQ(host_heap_used, used0);
    hear("K1ABC>APRS:>147.000MHz", 2000);
    CHECK_EQ(aprs_note_latest(&n), 8);
}

int main(void)
{
    test_parts();
    test_notices();
    return check_done("test_aprs_note");
}
