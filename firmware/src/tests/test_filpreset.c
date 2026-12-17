/* filpreset.c: the receive filter's preset widths as passband words */
#include "host.h"
#include "../drivers/passband.c"
#include "../drivers/filpreset.c"

/* radio.c's stock FIL1..3 words of the modes with presets */
static const uint32_t stock[FILP_MODES][3] = {
    [RADIO_LSB]  = { 0x20C28078, 0x20C2986C, 0x20C2B060 },
    [RADIO_USB]  = { 0x20828078, 0x2082986C, 0x2082B060 },
    [RADIO_CW]   = { 0x2042983C, 0x2103C20A, 0x2103C205 },
    [RADIO_CWR]  = { 0x2042983C, 0x2103C20A, 0x2103C205 },
    [RADIO_RTTY] = { 0x2042D088, 0x210DD20A, 0x210DD205 },
    [RADIO_AM]   = { 0x200118B4, 0x20019078, 0x2002083C },
};

/* the cut-off the SHARC designs from a passband (ssb.c: half the width;
 * am.c: the high edge), inside filt.h's 25 Hz .. 0.45 FS */
static void dsp_range(int mode, int lo, int hi)
{
    float fc = mode == RADIO_AM ? (float)hi : 0.5f * (float)(hi - lo);

    CHECK(fc >= 25.0f);
    CHECK(fc <= 0.45f * 48000.0f);
}

/* the presets asked for, per mode, Hz (AM: the whole passband) */
static void tables(void)
{
    static const int ssb[] = { 1800, 2100, 2400, 2700, 3000, 3600, 4500 };
    static const int cw[] = { 50, 100, 250, 500, 800, 1200 };
    static const int rtty[] = { 250, 350, 500, 2400 };
    static const int am[] = { 3000, 6000, 9000, 10000, 12000 };

    CHECK_EQ(filp_count(RADIO_USB), 7);
    CHECK_EQ(filp_count(RADIO_LSB), 7);
    CHECK_EQ(filp_count(RADIO_CW), 6);
    CHECK_EQ(filp_count(RADIO_CWR), 6);
    CHECK_EQ(filp_count(RADIO_RTTY), 4);
    CHECK_EQ(filp_count(RADIO_AM), 5);
    for (int i = 0; i < 7; i++)
        CHECK_EQ(filp_width(RADIO_USB, i), ssb[i]);
    for (int i = 0; i < 6; i++)
        CHECK_EQ(filp_width(RADIO_CW, i), cw[i]);
    for (int i = 0; i < 4; i++)
        CHECK_EQ(filp_width(RADIO_RTTY, i), rtty[i]);
    for (int i = 0; i < 5; i++)
        CHECK_EQ(filp_width(RADIO_AM, i), am[i]);
    /* none in FM, WFM, the digital voice modes */
    CHECK_EQ(filp_count(RADIO_FM), 0);
    CHECK_EQ(filp_count(RADIO_WFM), 0);
    CHECK_EQ(filp_count(RADIO_DV), 0);
    CHECK_EQ(filp_count(-1), 0);
    CHECK_EQ(filp_width(RADIO_USB, 7), 0);
    CHECK_EQ(filp_width(RADIO_USB, -1), 0);
    CHECK_EQ(filp_word(RADIO_FM, 0, stock[0]), 0u);
    CHECK_EQ(filp_word(RADIO_USB, 7, stock[RADIO_USB]), 0u);
    CHECK_EQ(filp_find(RADIO_CW, 800), 4);
    CHECK_EQ(filp_find(RADIO_CW, 900), -1);
}

/* every preset of every mode: a word the SHARC reads as that width, its
 * edges on the word's steps, inside the DSP's range; a stock width is the
 * stock word bit for bit */
static void words(void)
{
    for (int m = 0; m < FILP_MODES; m++)
        for (int i = 0; i < filp_count(m); i++) {
            uint32_t w = filp_word(m, i, stock[m]);
            int hz = filp_width(m, i), lo, hi;

            CHECK(passband_edges(w, &lo, &hi));
            CHECK_EQ(hi - lo, hz);
            dsp_range(m, lo, hi);
            if (w >> 24 == 0x20) {
                int l = (int)((w >> 16) & 3) << 8 | (int)((w >> 8) & 0xFF);

                /* the fields give the edges exactly: 12.5 and 25 Hz steps */
                CHECK_EQ((l - 0x280) * 25, lo * 2);
                CHECK_EQ((int)(w & 0xFF) * 25, hi);
                CHECK_EQ(w & 0xFFFC0000u, stock[m][0] & 0xFFFC0000u);   /* sideband flags */
            } else {
                CHECK_EQ(w >> 24, 0x21u);
                CHECK_EQ((int)(w & 0xFF) * 50, hz);
                CHECK_EQ(w & 0xFFFFFF00u, stock[m][1] & 0xFFFFFF00u);   /* stock's centre */
                CHECK(lo >= 0);
            }
            if (m == RADIO_LSB || m == RADIO_USB) {
                CHECK(lo >= 0);         /* never into the other sideband */
                CHECK(lo == 0 || lo + hi == 3000);  /* centred on 1500 Hz */
            }
            if (m == RADIO_AM)
                CHECK_EQ(lo, -hi);      /* about the carrier */
            for (int f = 0; f < 3; f++) {
                int a, b;

                passband_edges(stock[m][f], &a, &b);
                if (b - a == hz)
                    CHECK_EQ(w, stock[m][f]);
            }
        }
    /* some by hand */
    CHECK_EQ(filp_word(RADIO_USB, 1, stock[RADIO_USB]), 0x2082A466u);   /* 450 .. 2550 */
    CHECK_EQ(filp_word(RADIO_LSB, 6, stock[RADIO_LSB]), 0x20C280B4u);   /* 0 .. 4500 */
    CHECK_EQ(filp_word(RADIO_CW, 0, stock[RADIO_CW]), 0x2103C201u);     /* 50 Hz on 601 */
    CHECK_EQ(filp_word(RADIO_CW, 4, stock[RADIO_CW]), 0x2103C210u);     /* 800 */
    CHECK_EQ(filp_word(RADIO_RTTY, 1, stock[RADIO_RTTY]), 0x210DD207u); /* 350 */
    CHECK_EQ(filp_word(RADIO_AM, 4, stock[RADIO_AM]), 0x2000A0F0u);     /* +-6 kHz */
    /* each stock filter has a preset of its width */
    for (int m = 0; m < FILP_MODES; m++)
        for (int f = 0; f < 3; f++) {
            int a, b;

            passband_edges(stock[m][f], &a, &b);
            CHECK(filp_find(m, b - a) >= 0);
        }
}

/* the kept value: 0 stock, 1..count a preset */
static void slots(void)
{
    CHECK(filp_slot_ok(RADIO_USB, 0));
    CHECK(filp_slot_ok(RADIO_USB, 7));
    CHECK(!filp_slot_ok(RADIO_USB, 8));
    CHECK(!filp_slot_ok(RADIO_RTTY, 5));
    CHECK(!filp_slot_ok(RADIO_AM, -1));
    CHECK(filp_slot_ok(RADIO_FM, 0));
    CHECK(!filp_slot_ok(RADIO_FM, 1));
}

static void text(void)
{
    char t[16];

    filp_text(t, sizeof t, 2400, 0);
    CHECK_STR(t, "2.4k");
    filp_text(t, sizeof t, 2400, 150);
    CHECK_STR(t, "2.4k +150");
    filp_text(t, sizeof t, 500, -1200);
    CHECK_STR(t, "500 -1200");
    filp_text(t, sizeof t, 12000, 0);
    CHECK_STR(t, "12.0k");
    filp_text(t, 6, 2400, 150);         /* cut short, still ended */
    CHECK_EQ((int)strlen(t), 5);
}

int main(void)
{
    tables();
    words();
    slots();
    text();
    return check_done("test_filpreset");
}
