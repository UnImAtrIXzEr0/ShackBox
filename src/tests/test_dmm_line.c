/* dmm_line.c: the bridge's DMM1 line (good ones, and those refused),
 * the values' scaling, their text, and DMM.TXT */
#include "host.h"
#include "../app/dmm_line.c"
#include "../app/home_cfg.c"

static int parse(const char *s, struct dmm_reading *r)
{
    return dmm_parse(s, (int)strlen(s), r);
}

static void test_good(void)
{
    struct dmm_reading r;

    CHECK_EQ(parse("DMM1 seq=42 ok=1 meter=OW18E fn=VDC val=12.345 unit=V flags=AUTO\n", &r), DMM_OK);
    CHECK_EQ(r.seq, 42);
    CHECK_EQ(r.ok, 1);
    CHECK_STR(r.meter, "OW18E");
    CHECK_EQ(r.fn, DMM_FN_VDC);
    CHECK_EQ(r.unit, DMM_U_V);
    CHECK_EQ(r.nano, 12345000000LL);
    CHECK_STR(r.val, "12.345");
    CHECK_EQ(r.flags, DMM_FL_AUTO);
    CHECK_EQ(r.ol, 0);

    /* \r\n, keys in another order, several flags, "-" for none */
    CHECK_EQ(parse("DMM1 unit=mA val=-0.25 fn=ADC ok=1 seq=4294967295 flags=HOLD,REL,LOWBAT\r\n", &r), DMM_OK);
    CHECK_EQ(r.seq, 4294967295u);
    CHECK_EQ(r.nano, -250000LL);        /* -0.25 mA = -0.00025 A */
    CHECK_EQ(r.flags, DMM_FL_HOLD | DMM_FL_REL | DMM_FL_LOWBAT);
    CHECK_STR(r.meter, "");
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=OHM val=4.7 unit=kohm flags=-\n", &r), DMM_OK);
    CHECK_EQ(r.flags, 0);
    CHECK_EQ(r.nano, 4700LL * DMM_NANO);
    CHECK_EQ(dmm_family(r.unit), DMM_FAM_OHM);

    /* every unit to its family's base */
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=999.9 unit=mV\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 999900000LL);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=ADC val=12 unit=uA\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 12000LL);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=OHM val=1.5 unit=Mohm\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 1500000LL * DMM_NANO);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=CAP val=47 unit=nF\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 47000000LL);       /* 0.047 uF */
    CHECK_EQ(dmm_family(r.unit), DMM_FAM_CAP);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=CAP val=2.2 unit=mF\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 2200LL * DMM_NANO);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=HZ val=7.074 unit=MHz\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 7074000LL * DMM_NANO);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=HZ val=50.01 unit=kHz\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 50010LL * DMM_NANO);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=DUTY val=50.0 unit=%\n", &r), DMM_OK);
    CHECK_EQ(dmm_family(r.unit), DMM_FAM_PCT);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=TEMPF val=-40 unit=F\n", &r), DMM_OK);
    CHECK_EQ(r.nano, -40LL * DMM_NANO);
    CHECK_EQ(dmm_family(r.unit), DMM_FAM_F);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=TEMPC val=+21.5 unit=C\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 21500000000LL);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=.5 unit=V\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 500000000LL);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=0.0000000001 unit=V\n", &r), DMM_OK);
    CHECK_EQ(r.nano, 0);                /* finer than a nano-volt: dropped */
}

static void test_ol_and_none(void)
{
    struct dmm_reading r;

    CHECK_EQ(parse("DMM1 seq=7 ok=1 meter=B35T fn=OHM val=OL unit=Mohm flags=AUTO\n", &r), DMM_OK);
    CHECK_EQ(r.ol, 1);
    CHECK_STR(r.val, "OL");
    CHECK_EQ(parse("DMM1 seq=7 ok=1 fn=VDC val=-OL unit=V\n", &r), DMM_OK);
    CHECK_EQ(r.ol, 1);
    CHECK_STR(r.val, "-OL");

    CHECK_EQ(parse("DMM1 seq=9 ok=0 why=no-meter\n", &r), DMM_OK);
    CHECK_EQ(r.ok, 0);
    CHECK_EQ(r.seq, 9);
    CHECK_EQ(r.why, DMM_WHY_NO_METER);
    CHECK_EQ(parse("DMM1 seq=9 ok=0 why=stale\n", &r), DMM_OK);
    CHECK_EQ(r.why, DMM_WHY_STALE);
    CHECK_EQ(parse("DMM1 seq=9 ok=0 why=on-fire\n", &r), DMM_OK);       /* not known: an error */
    CHECK_EQ(r.why, DMM_WHY_ERROR);
    CHECK_EQ(parse("DMM1 seq=9 ok=0\n", &r), DMM_OK);
    CHECK_EQ(r.why, DMM_WHY_ERROR);
}

/* later bridges' keys, fns and flags: skipped */
static void test_unknown(void)
{
    struct dmm_reading r;

    CHECK_EQ(parse("DMM1 seq=3 age=120 ok=1 rssi=-60 fn=VDC val=1.000 unit=V flags=AUTO,PEAK,MAX bat=80 x\n",
                   &r), DMM_OK);
    CHECK_EQ(r.nano, DMM_NANO);
    CHECK_EQ(r.flags, DMM_FL_AUTO | DMM_FL_MAX);
    CHECK_EQ(parse("DMM1 seq=3 ok=1 fn=HFE val=120 unit=V\n", &r), DMM_OK);
    CHECK_EQ(r.fn, DMM_FN_OTHER);
    CHECK_EQ(parse("DMM1  seq=3   ok=1 fn=NCV val=0 unit=V  \n", &r), DMM_OK);      /* extra spaces */
    CHECK_EQ(r.fn, DMM_FN_NCV);
    CHECK_EQ(parse("DMM1 seq=3 ok=1 meter=A_meter_name_far_too_long_to_keep fn=VDC val=1 unit=V\n", &r),
             DMM_OK);
    CHECK_EQ(strlen(r.meter), DMM_METER_MAX);
}

static void test_refused(void)
{
    struct dmm_reading r;
    char t[200];

    CHECK_EQ(dmm_parse("", 0, &r), DMM_E_EMPTY);
    CHECK_EQ(dmm_parse(0, 5, &r), DMM_E_EMPTY);
    /* truncated: no '\n' */
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=12.3", &r), DMM_E_TRUNC);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=12.345 unit=V flags=AUTO", &r), DMM_E_TRUNC);
    /* wrong prefix */
    CHECK_EQ(parse("DMM2 seq=1 ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_PREFIX);
    CHECK_EQ(parse("DMM10 seq=1 ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_PREFIX);
    CHECK_EQ(parse("dmm1 seq=1 ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_PREFIX);
    CHECK_EQ(parse(" DMM1 seq=1 ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_PREFIX);
    CHECK_EQ(parse("HTTP/1.1 400 Bad Request\n", &r), DMM_E_PREFIX);
    CHECK_EQ(parse("\n", &r), DMM_E_PREFIX);
    /* too long: a line of 121, and 130 bytes with no end */
    memset(t, 0, sizeof t);
    format(t, sizeof t, "DMM1 seq=1 ok=1 fn=VDC val=1 unit=V pad=");
    while (strlen(t) < DMM_LINE_MAX)
        t[strlen(t)] = 'x';
    t[DMM_LINE_MAX] = '\n';
    CHECK_EQ(parse(t, &r), DMM_OK);     /* 120: the most */
    t[DMM_LINE_MAX] = 'x';
    t[DMM_LINE_MAX + 1] = '\n';
    CHECK_EQ(parse(t, &r), DMM_E_LONG);
    t[DMM_LINE_MAX + 1] = 'x';
    for (int i = DMM_LINE_MAX + 2; i < 130; i++)
        t[i] = 'x';
    CHECK_EQ(dmm_parse(t, 130, &r), DMM_E_LONG);
    /* not ASCII */
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=OHM val=1 unit=\xCE\xA9\n", &r), DMM_E_BYTE);
    CHECK_EQ(parse("DMM1 seq=1\tok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_BYTE);
    /* missing fields */
    CHECK_EQ(parse("DMM1\n", &r), DMM_E_MISSING);
    CHECK_EQ(parse("DMM1 ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_MISSING);
    CHECK_EQ(parse("DMM1 seq=1 fn=VDC val=1 unit=V\n", &r), DMM_E_MISSING);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 val=1 unit=V\n", &r), DMM_E_MISSING);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC unit=V\n", &r), DMM_E_MISSING);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=1\n", &r), DMM_E_MISSING);
    /* values not readable */
    CHECK_EQ(parse("DMM1 seq=x ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=4294967296 ok=1 fn=VDC val=1 unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=2 fn=VDC val=1 unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=1.2.3 unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=- unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=. unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val= unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=1e3 unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=1234567890123456 unit=V\n", &r), DMM_E_VALUE);
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=OHM val=99999999 unit=Mohm\n", &r), DMM_E_VALUE);  /* past int64 */
    CHECK_EQ(parse("DMM1 seq=1 ok=1 fn=VDC val=1 unit=volt\n", &r), DMM_E_VALUE);
    /* ok=0 needs no value */
    CHECK_EQ(parse("DMM1 seq=1 ok=0 val=junk!\n", &r), DMM_OK);
    CHECK(*dmm_err_name(DMM_E_LONG) != '?');
}

static void test_show(void)
{
    char t[32];

    dmm_show(t, sizeof t, 12345000000LL, DMM_FAM_V);
    CHECK_STR(t, "12.35 V");
    dmm_show(t, sizeof t, 999900000LL, DMM_FAM_V);
    CHECK_STR(t, "999.9 mV");
    dmm_show(t, sizeof t, -120000000LL, DMM_FAM_V);
    CHECK_STR(t, "-120.0 mV");
    dmm_show(t, sizeof t, 0, DMM_FAM_V);
    CHECK_STR(t, "0.000 mV");
    dmm_show(t, sizeof t, 1000LL * DMM_NANO, DMM_FAM_V);
    CHECK_STR(t, "1000 V");
    dmm_show(t, sizeof t, 12000LL, DMM_FAM_A);
    CHECK_STR(t, "12.00 uA");
    dmm_show(t, sizeof t, 250000000LL, DMM_FAM_A);
    CHECK_STR(t, "250.0 mA");
    dmm_show(t, sizeof t, 4700LL * DMM_NANO, DMM_FAM_OHM);
    CHECK_STR(t, "4.700 kohm");
    dmm_show(t, sizeof t, 1500000LL * DMM_NANO, DMM_FAM_OHM);
    CHECK_STR(t, "1.500 Mohm");
    dmm_show(t, sizeof t, 47000000LL, DMM_FAM_CAP);
    CHECK_STR(t, "47.00 nF");
    dmm_show(t, sizeof t, 7074000LL * DMM_NANO, DMM_FAM_HZ);
    CHECK_STR(t, "7.074 MHz");
    dmm_show(t, sizeof t, 9999600000LL, DMM_FAM_C);      /* rounded up past 4 figures */
    CHECK_STR(t, "10.000 C");
    dmm_show(t, sizeof t, -1, DMM_FAM_V);                /* rounds to nothing: no "-" */
    CHECK_STR(t, "0.000 mV");
    dmm_show(t, sizeof t, 50LL * DMM_NANO, DMM_FAM_PCT);
    CHECK_STR(t, "50.00 %");
    dmm_show(t, sizeof t, DMM_GAP, DMM_FAM_V);
    CHECK_STR(t, "--");
    dmm_show(t, sizeof t, INT64_MAX, DMM_FAM_NONE);      /* no overflow */
    CHECK(t[0] == '9');
    dmm_flags_text(t, sizeof t, DMM_FL_AUTO | DMM_FL_LOWBAT, ' ');
    CHECK_STR(t, "AUTO LOWBAT");
    dmm_flags_text(t, sizeof t, 0, ' ');
    CHECK_STR(t, "");
    dmm_flags_text(t, 6, 0x3F, ';');
    CHECK_STR(t, "AUTO;");
}

static void test_cfg(void)
{
    struct dmm_cfg c;
    int bad;

    dmm_cfg_default(&c);
    CHECK_STR(c.host, "192.168.4.1");
    CHECK_EQ(c.ip, 0xC0A80401u);
    CHECK_EQ(c.port, 7060);
    dmm_cfg_parse("# the bridge\r\nHOST=10.0.0.42\r\nport = 7061\r\n\r\n", &c, &bad);
    CHECK_STR(c.host, "10.0.0.42");
    CHECK_EQ(c.ip, 0x0A00002Au);
    CHECK_EQ(c.port, 7061);
    CHECK_EQ(bad, 0);
    dmm_cfg_parse("host=dmm-bridge.lan\nPORT=0\nPORT=70000\nCOLOR=red\nHOST=bad host\nHOST=\n", &c, &bad);
    CHECK_STR(c.host, "dmm-bridge.lan");
    CHECK_EQ(c.ip, 0);                  /* a name: looked up */
    CHECK_EQ(c.port, 7061);             /* the bad ones: the one before kept */
    CHECK_EQ(bad, 5);
    dmm_cfg_parse("", &c, &bad);
    CHECK_EQ(bad, 0);
}

int main(void)
{
    test_good();
    test_ol_and_none();
    test_unknown();
    test_refused();
    test_show();
    test_cfg();
    return check_done("test_dmm_line");
}
