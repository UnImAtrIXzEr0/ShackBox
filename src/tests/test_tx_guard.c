/* tx_guard.c: the transmit safeguards' decisions. The band edges below are
 * written out from 47 CFR 97.301 (eCFR 2026-12-01), not taken from the
 * table under test, so a wrong table entry fails here. */
#include "host.h"
#include "lib.h"
#include "../drivers/tx_guard.c"

#define MHZ(x) ((uint32_t)((x) * 1000000.0 + 0.5))

static int ok(uint32_t hz, int mode)
{
    return tx_guard_freq(hz, mode, 0) == TXG_OK;
}

/* the US allocations the plan must hold, edge to edge */
static const struct { uint32_t lo, hi; } law[] = {
    { 1800000, 2000000 }, { 3500000, 4000000 }, { 7000000, 7300000 },
    { 10100000, 10150000 }, { 14000000, 14350000 }, { 18068000, 18168000 },
    { 21000000, 21450000 }, { 24890000, 24990000 }, { 28000000, 29700000 },
    { 50000000, 54000000 }, { 144000000, 148000000 }, { 430000000, 450000000 },
};

static void edges(void)
{
    int n = (int)(sizeof law / sizeof law[0]);

    CHECK_EQ(tx_guard_n_bands, n);
    for (int i = 0; i < n; i++) {
        /* a keyed carrier (CW, +-1000 Hz): inside by its width, not 1 Hz more */
        CHECK(ok(law[i].lo + 1000, RADIO_CW));
        CHECK(!ok(law[i].lo + 999, RADIO_CW));
        CHECK(ok(law[i].hi - 1000, RADIO_CW));
        CHECK(!ok(law[i].hi - 999, RADIO_CW));
        /* the allocation itself, and 1 Hz past each edge */
        CHECK(tx_guard_band_of(law[i].lo, law[i].hi) >= 0);
        CHECK_EQ(tx_guard_band_of(law[i].lo - 1, law[i].lo + 10), -1);
        CHECK_EQ(tx_guard_band_of(law[i].hi - 10, law[i].hi + 1), -1);
        /* the middle, in each transmitting mode */
        for (int m = RADIO_LSB; m < RADIO_MODES; m++)
            if (m != RADIO_WFM)
                CHECK(ok(law[i].lo / 2 + law[i].hi / 2, m));
    }
}

static void sidebands(void)
{
    /* V/UHF, where the IF's sideband is known (dsp/tx.c): USB above, LSB below */
    CHECK(ok(MHZ(144.000), RADIO_USB));
    CHECK(!ok(MHZ(144.000), RADIO_LSB));
    CHECK(ok(MHZ(144.003), RADIO_LSB));
    CHECK(!ok(MHZ(144.0029), RADIO_LSB));
    CHECK(ok(MHZ(147.997), RADIO_USB));
    CHECK(!ok(MHZ(147.9971), RADIO_USB));
    CHECK(ok(MHZ(148.000), RADIO_LSB));
    CHECK(!ok(MHZ(148.000), RADIO_USB));
    CHECK(ok(MHZ(430.000), RADIO_USB));
    CHECK(!ok(MHZ(430.000), RADIO_LSB));
    CHECK(!ok(MHZ(449.999), RADIO_USB));
    /* HF: not checked, so both sides must fit, whichever is asked */
    CHECK(!TX_GUARD_HF_SIDEBAND_CHECKED);
    CHECK(!ok(MHZ(7.0002), RADIO_LSB));
    CHECK(!ok(MHZ(7.0002), RADIO_USB));
    CHECK(ok(MHZ(7.003), RADIO_LSB));
    CHECK(ok(MHZ(7.003), RADIO_USB));
    CHECK(!ok(MHZ(14.3499), RADIO_USB));
    CHECK(!ok(MHZ(14.3480), RADIO_USB));
    CHECK(ok(MHZ(14.347), RADIO_USB));
    CHECK(ok(MHZ(14.200), RADIO_USB));
    CHECK(!ok(MHZ(14.400), RADIO_USB));
    CHECK(!ok(MHZ(28.000), RADIO_USB));
    CHECK(ok(MHZ(29.697), RADIO_LSB));
    /* 6 m is above 30 MHz: its sideband is the V/UHF one */
    CHECK(ok(MHZ(50.000), RADIO_USB));
    CHECK(!ok(MHZ(50.000), RADIO_LSB));
}

static void modes(void)
{
    /* FM +-8 kHz */
    CHECK(ok(MHZ(146.520), RADIO_FM));
    CHECK(ok(MHZ(147.992), RADIO_FM));
    CHECK(!ok(MHZ(147.995), RADIO_FM));
    CHECK(!ok(MHZ(144.005), RADIO_FM));
    CHECK(!ok(MHZ(144.005), RADIO_DMR));
    CHECK(ok(MHZ(438.500), RADIO_DV));
    CHECK(ok(MHZ(433.000), RADIO_M17));
    CHECK(!ok(MHZ(449.995), RADIO_FM));
    /* AM +-5 kHz */
    CHECK(ok(MHZ(29.000), RADIO_AM));
    CHECK(!ok(MHZ(29.697), RADIO_AM));
    /* WFM never, in a band or not */
    CHECK_EQ(tx_guard_freq(MHZ(146.520), RADIO_WFM, 0), TXG_NO_MODE);
    CHECK_EQ(tx_guard_freq(MHZ(98.100), RADIO_WFM, 0), TXG_NO_MODE);
    CHECK_EQ(tx_guard_freq(MHZ(146.520), RADIO_MODES, 0), TXG_NO_MODE);
    CHECK_EQ(tx_guard_freq(MHZ(146.520), -1, 0), TXG_NO_MODE);
    /* the digital modulator (FT8) as SSB */
    CHECK_EQ(tx_guard_freq(MHZ(14.074), RADIO_USB, 1), TXG_OK);
    CHECK_EQ(tx_guard_freq(MHZ(50.313), RADIO_USB, 1), TXG_OK);
    CHECK_EQ(tx_guard_freq(MHZ(144.174), RADIO_USB, 1), TXG_OK);
    CHECK_EQ(tx_guard_freq(MHZ(147.998), RADIO_USB, 1), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(MHZ(147.998), RADIO_FM, 1), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(MHZ(14.074), RADIO_WFM, 1), TXG_NO_MODE);
}

static void not_amateur(void)
{
    /* the ones the audit names */
    CHECK_EQ(tx_guard_freq(MHZ(121.5), RADIO_AM, 0), TXG_OUT_OF_BAND);     /* aviation emergency */
    CHECK_EQ(tx_guard_freq(MHZ(156.8), RADIO_FM, 0), TXG_OUT_OF_BAND);     /* marine 16 */
    CHECK_EQ(tx_guard_freq(MHZ(406.025), RADIO_FM, 0), TXG_OUT_OF_BAND);   /* EPIRB */
    CHECK_EQ(tx_guard_freq(MHZ(1.0), RADIO_AM, 0), TXG_OUT_OF_BAND);       /* AM broadcast */
    CHECK_EQ(tx_guard_freq(MHZ(151.0), RADIO_FM, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(MHZ(162.55), RADIO_FM, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(4630000, RADIO_USB, 0), TXG_OUT_OF_BAND);       /* Alaska emergency */
    CHECK_EQ(tx_guard_freq(MHZ(11.175), RADIO_USB, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(MHZ(27.185), RADIO_AM, 0), TXG_OUT_OF_BAND);    /* CB 19 */
    CHECK_EQ(tx_guard_freq(MHZ(70.200), RADIO_FM, 0), TXG_OUT_OF_BAND);    /* 4 m: not US */
    CHECK_EQ(tx_guard_freq(MHZ(223.5), RADIO_FM, 0), TXG_OUT_OF_BAND);     /* 1.25 m: not this radio */
    /* 60 m: refused, every channel (97.303(h)) and the segment */
    CHECK_EQ(tx_guard_freq(5330500, RADIO_USB, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(5346500, RADIO_USB, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(5357000, RADIO_USB, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(5371500, RADIO_CW, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(5403500, RADIO_USB, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(5360000, RADIO_USB, 0), TXG_OUT_OF_BAND);
    /* 420-430 MHz: north of Line A not allowed; left out by default */
    CHECK(!TX_GUARD_70CM_FROM_420);
    CHECK_EQ(tx_guard_freq(MHZ(425.0), RADIO_FM, 0), TXG_OUT_OF_BAND);
    /* the receive coverage the PA has bias on: 108-200 and 400-470 MHz,
     * every 5 kHz in FM; only 144-148 (with FM's width) and 430-450 pass */
    {
        int bad = 0, good = 0;

        for (uint32_t hz = 108000000; hz <= 200000000; hz += 5000) {
            int in = hz >= 144008000 && hz <= 147992000;

            if (ok(hz, RADIO_FM) != in)
                bad++;
            good += in;
        }
        for (uint32_t hz = 400000000; hz <= 470000000; hz += 5000) {
            int in = hz >= 430008000 && hz <= 449992000;

            if (ok(hz, RADIO_FM) != in)
                bad++;
            good += in;
        }
        CHECK_EQ(bad, 0);
        CHECK(good > 4000);
    }
    /* all of HF coverage, every 1 kHz in CW: inside the HF allocations only */
    {
        int bad = 0;

        for (uint32_t hz = 30000; hz <= 30000000; hz += 1000) {
            int in = 0;

            for (int i = 0; i < 9; i++)
                if (hz >= law[i].lo + 1000 && hz <= law[i].hi - 1000)
                    in = 1;
            if (ok(hz, RADIO_CW) != in)
                bad++;
        }
        CHECK_EQ(bad, 0);
    }
    /* no wrap at the ends of 32 bits */
    CHECK_EQ(tx_guard_freq(0, RADIO_FM, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(500, RADIO_LSB, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_freq(0xFFFFFFFFu, RADIO_FM, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_band_of(5, 4), -1);
}

static void keying(void)
{
    char t[64];

    tx_guard_init();
    CHECK(!tx_guard_note(t, sizeof t));
    CHECK_EQ(tx_guard_may_key(TXG_SRC_MIC, MHZ(146.52), RADIO_FM, 0), TXG_OK);
    CHECK(!tx_guard_note(t, sizeof t));                 /* nothing to say */
    CHECK_EQ(tx_guard_may_key(TXG_SRC_MIC, MHZ(151.0), RADIO_FM, 0), TXG_OUT_OF_BAND);
    CHECK(tx_guard_note(t, sizeof t));
    CHECK_STR(t, "TX refused:\noutside the amateur band");
    CHECK(!tx_guard_note(t, sizeof t));                 /* once */
    CHECK_EQ(tx_guard_may_key(TXG_SRC_BT, MHZ(156.8), RADIO_FM, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_may_key(TXG_SRC_ASKED, MHZ(121.5), RADIO_AM, 0), TXG_OUT_OF_BAND);
    CHECK_EQ(tx_guard_may_key(TXG_SRC_ASKED, MHZ(146.52), RADIO_WFM, 0), TXG_NO_MODE);
    CHECK(tx_guard_note(t, sizeof t));
    CHECK_STR(t, "TX refused:\nno transmit in this mode");
    CHECK_EQ(tx_guard_feature("AUTO TUNE"), TXG_LOCKED);
    CHECK(tx_guard_note(t, sizeof t));
    CHECK_STR(t, "AUTO TUNE:\nlocked until bench-checked");
    CHECK_STR(tx_guard_why_text(-1), "?");
    CHECK_STR(tx_guard_why_text(TXG_WHY_N), "?");
}

int main(void)
{
    edges();
    sidebands();
    modes();
    not_amateur();
    keying();
    return check_done("test_tx_guard");
}
