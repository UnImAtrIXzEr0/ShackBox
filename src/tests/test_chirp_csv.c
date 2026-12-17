/* chirp_csv.c and chirp_file.c: CHIRP's generic CSV read and written
 * (docs/CHIRP.md), and CHIRP.CSV imported from and exported to a FAT16
 * card image in RAM (as test_memory.c).
 *
 * The fixtures (tests/data/chirp/, docs/PROVENANCE.md) and the strings
 * here are written by hand from CHIRP's public CSV documentation, with
 * made-up channels and N0CALL-style names; no file from CHIRP or its code. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "rtos.h"
#include "../fs/fat.c"
#include "../fs/sd_paths.c"
#include "../app/memory.c"
#include "../app/chirp_csv.c"
#include "../app/chirp_file.c"

/* the IC-705's receive coverage (Icom's published specification): 30 kHz
 * to 199.999999 MHz and 400 to 470 MHz. The firmware passes radio.c's
 * radio_can_tune, which also opens 200-400 MHz to look at. */
int radio_can_tune(uint32_t hz)
{
    return (hz >= 30000 && hz < 200000000) || (hz >= 400000000 && hz <= 470000000);
}

int card_open(void)
{
    return E_NOCARD;                    /* ic705_dir is set by the test */
}

#define ROWS_MAX 400
static struct chirp_row rows[ROWS_MAX];
static int n_rows;

static void collect(void *ctx, const struct chirp_row *r)
{
    (void)ctx;
    if (n_rows < ROWS_MAX)
        rows[n_rows] = *r;
    n_rows++;
}

/* @text through a reader, @chunk bytes at a time (0: all at once): the
 * reader's answer; the rows in rows[] */
static int read_text(const char *text, int len, int chunk)
{
    static struct chirp_rd rd;

    n_rows = 0;
    chirp_rd_init(&rd, radio_can_tune, collect, 0);
    if (!chunk)
        chunk = len ? len : 1;
    for (int o = 0; o < len; o += chunk)
        chirp_rd_feed(&rd, text + o, len - o < chunk ? len - o : chunk);
    return chirp_rd_end(&rd);
}

static int read_str(const char *text)
{
    return read_text(text, (int)strlen(text), 0);
}

static char file_buf[8192];

static int load_fixture(const char *name)
{
    static const char *const dirs[] = { "../../tests/data/chirp/", "tests/data/chirp/", "../tests/data/chirp/" };
    for (int i = 0; i < 3; i++) {
        char path[128];
        FILE *fp;
        int n;

        snprintf(path, sizeof path, "%s%s", dirs[i], name);
        if (!(fp = fopen(path, "rb")))
            continue;
        n = (int)fread(file_buf, 1, sizeof file_buf - 1, fp);
        fclose(fp);
        file_buf[n] = 0;
        return n;
    }
    CHECK(!"the fixture was found");
    return 0;
}

static const struct chirp_row *row_for(int ch)
{
    for (int i = 0; i < n_rows && i < ROWS_MAX; i++)
        if (rows[i].ch == ch - 1)
            return &rows[i];
    return 0;
}

/* ------------------------------------------------------------ values */

static void test_mhz(void)
{
    uint32_t hz = 0;

    CHECK(chirp_parse_mhz("146.520000", &hz) && hz == 146520000);
    CHECK(chirp_parse_mhz("146.52", &hz) && hz == 146520000);
    CHECK(chirp_parse_mhz("146", &hz) && hz == 146000000);       /* MHz, not Hz */
    CHECK(chirp_parse_mhz(".5", &hz) && hz == 500000);
    CHECK(chirp_parse_mhz("7.074", &hz) && hz == 7074000);
    CHECK(chirp_parse_mhz("0.540000", &hz) && hz == 540000);
    CHECK(chirp_parse_mhz("146.52000000", &hz) && hz == 146520000);   /* zeros past 6 decimals */
    CHECK(chirp_parse_mhz("4000.000000", &hz) && hz == 4000000000u);
    CHECK(!chirp_parse_mhz("146.5200001", &hz));               /* finer than a hertz */
    CHECK(!chirp_parse_mhz("4001", &hz));                      /* past 32 bits */
    CHECK(!chirp_parse_mhz("99999999999", &hz));
    CHECK(!chirp_parse_mhz("", &hz));
    CHECK(!chirp_parse_mhz(".", &hz));
    CHECK(!chirp_parse_mhz("0", &hz));
    CHECK(!chirp_parse_mhz("0.000000", &hz));
    CHECK(!chirp_parse_mhz("146.52.1", &hz));
    CHECK(!chirp_parse_mhz("-146.52", &hz));
    CHECK(!chirp_parse_mhz("146,52", &hz));
    CHECK(!chirp_parse_mhz("1e2", &hz));
}

static void test_modes(void)
{
    static const struct { const char *s; int mode, narrow; } t[] = {
        { "FM", RADIO_FM, 0 }, { "NFM", RADIO_FM, 1 }, { "WFM", RADIO_WFM, 0 }, { "AM", RADIO_AM, 0 },
        { "USB", RADIO_USB, 0 }, { "LSB", RADIO_LSB, 0 }, { "CW", RADIO_CW, 0 }, { "DV", RADIO_DV, 0 },
        { "DN", RADIO_YSF, 0 }, { "nfm", RADIO_FM, 1 }, { "RTTY", RADIO_RTTY, 0 }, { "DMR", RADIO_DMR, 0 },
        { "P25", RADIO_P25, 0 }, { "M17", RADIO_M17, 0 }, { "NXDN-N", RADIO_NXDN48, 0 }, { "NXDN", RADIO_NXDN96, 0 },
        { "YSF", RADIO_YSF, 0 },
        { "CW-R", -1, 0 }, { "CWR", -1, 0 }, { "Auto", -1, 0 }, { "DIG", -1, 0 }, { "NAM", -1, 0 },
        { "", -1, 0 }, { "F M", -1, 0 },
    };

    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        int narrow = -1;

        CHECK_EQ(chirp_parse_mode(t[i].s, &narrow), t[i].mode);
        if (t[i].mode >= 0)
            CHECK_EQ(narrow, t[i].narrow);
    }
    /* every mode the channel can hold and the radio works comes back as itself */
    for (int m = 0; m < RADIO_MODES; m++) {
        int narrow;

        if (m != RADIO_CWR)
            CHECK_EQ(chirp_parse_mode(chirp_mode_name(m), &narrow), m);
    }
    CHECK_STR(chirp_mode_name(RADIO_YSF), "DN");
    CHECK_STR(chirp_mode_name(RADIO_FM), "FM");
}

/* ------------------------------------------------------------ reading */

static void test_full_fixture(void)
{
    int n = load_fixture("full.csv");
    const struct chirp_row *r;

    CHECK_EQ(read_text(file_buf, n, 0), CHIRP_R_OK);
    CHECK_EQ(n_rows, 13);
    for (int i = 0; i < n_rows; i++)
        CHECK_EQ(rows[i].why, CHIRP_OK);
    CHECK_EQ(rows[0].line, 2);                 /* the header is line 1 (after the BOM) */
    CHECK_EQ(rows[12].line, 14);
    r = row_for(1);
    CHECK(r && r->c.hz == 146520000 && r->c.mode == RADIO_FM && r->drops == 0);
    CHECK_STR(r ? r->c.name : "", "N0CALL");
    r = row_for(2);
    CHECK(r && r->drops == (CHIRP_DROP_OFFSET | CHIRP_DROP_TONE) && r->c.hz == 146940000);
    r = row_for(3);
    CHECK(r && r->drops == (CHIRP_DROP_OFFSET | CHIRP_DROP_TONE | CHIRP_DROP_SKIP | CHIRP_DROP_NARROW));
    CHECK(r && r->c.mode == RADIO_FM && r->c.hz == 147300000);
    r = row_for(4);                            /* split: the receive frequency kept */
    CHECK(r && r->c.hz == 446000000 && r->drops == (CHIRP_DROP_OFFSET | CHIRP_DROP_TONE | CHIRP_DROP_SKIP));
    r = row_for(5);
    CHECK(r && r->drops == (CHIRP_DROP_TXOFF | CHIRP_DROP_TONE));
    r = row_for(6);
    CHECK(r && r->c.mode == RADIO_WFM && r->drops == CHIRP_DROP_TONE);
    CHECK(row_for(7) && row_for(7)->c.mode == RADIO_AM);
    CHECK(row_for(8) && row_for(8)->c.mode == RADIO_USB && row_for(8)->c.hz == 14074000);
    CHECK(row_for(9) && row_for(9)->c.mode == RADIO_LSB);
    CHECK(row_for(10) && row_for(10)->c.mode == RADIO_CW);
    r = row_for(11);
    CHECK(r && r->c.mode == RADIO_DV && r->drops == (CHIRP_DROP_OFFSET | CHIRP_DROP_DSTAR));
    CHECK(row_for(12) && row_for(12)->c.mode == RADIO_YSF && row_for(12)->drops == 0);
    r = row_for(100);
    CHECK(r && r->c.hz == 446500000);
    CHECK_STR(r ? r->c.name : "", "LAST ONE");
}

static void test_reordered_fixture(void)
{
    int n = load_fixture("reordered.csv");
    const struct chirp_row *r;

    CHECK_EQ(read_text(file_buf, n, 0), CHIRP_R_OK);
    CHECK_EQ(n_rows, 5);
    r = row_for(20);                           /* a comma in quotes; the channel keeps none */
    CHECK(r && r->why == CHIRP_OK && r->c.mode == RADIO_USB && r->c.hz == 3573000);
    CHECK_STR(r ? r->c.name : "", "FT8  80M");
    CHECK(r && r->drops == CHIRP_DROP_NAME);
    r = row_for(21);                           /* no Mode: FM; "" a quote */
    CHECK(r && r->why == CHIRP_OK && r->c.mode == RADIO_FM && r->drops == 0);
    CHECK_STR(r ? r->c.name : "", "Say \"hi\"");
    r = row_for(22);                           /* blanks around, unquoted */
    CHECK_STR(r ? r->c.name : "", "MW LOW");
    CHECK(r && r->c.hz == 540000 && r->c.mode == RADIO_AM);
    r = row_for(23);                           /* a quoted Location and Frequency */
    CHECK(r && r->why == CHIRP_OK && r->c.hz == 433500000);
    r = row_for(24);                           /* cut to MEM_NAME */
    CHECK_STR(r ? r->c.name : "", "A NAME LONGER TH");
    CHECK(r && r->drops == CHIRP_DROP_NAME);
}

static void test_bad_fixture(void)
{
    static const struct { int line, why; } want[] = {
        { 2, CHIRP_W_LOCATION }, { 3, CHIRP_W_LOCATION }, { 4, CHIRP_W_LOCATION }, { 5, CHIRP_W_FREQ },
        { 6, CHIRP_W_FREQ }, { 7, CHIRP_W_RANGE }, { 8, CHIRP_W_RANGE }, { 9, CHIRP_W_RANGE },
        { 10, CHIRP_W_MODE }, { 11, CHIRP_W_MODE }, { 12, CHIRP_W_DUPLEX }, { 13, CHIRP_W_TONE },
        { 14, CHIRP_W_SKIP }, { 15, CHIRP_OK }, { 16, CHIRP_OK }, { 17, CHIRP_W_FREQ },
    };
    int n = load_fixture("bad.csv");
    static struct chirp_import imp;
    static struct chirp_rd rd;

    CHECK_EQ(read_text(file_buf, n, 0), CHIRP_R_OK);
    CHECK_EQ(n_rows, 16);
    for (int i = 0; i < n_rows && i < 16; i++) {
        CHECK_EQ(rows[i].line, want[i].line);
        CHECK_EQ(rows[i].why, want[i].why);
    }
    CHECK_STR(rows[0].what, "0");
    CHECK_STR(rows[5].what, "1296.000000");
    CHECK_STR(rows[8].what, "Auto");
    /* staged: the second row for channel 40 is skipped, the first kept */
    memset(&imp, 0, sizeof imp);
    chirp_rd_init(&rd, radio_can_tune, chirp_file_stage, &imp);
    chirp_rd_feed(&rd, file_buf, n);
    CHECK_EQ(chirp_rd_end(&rd), CHIRP_R_OK);
    CHECK_EQ(imp.rows, 16);
    CHECK_EQ(imp.taken, 1);
    CHECK_EQ(imp.skipped, 15);
    CHECK(imp.set[39] && imp.ch[39].hz == 146520000);
    CHECK_STR(imp.ch[39].name, "GOOD");
    CHECK_EQ(imp.n_first, CHIRP_FIRST);
    CHECK_EQ(imp.first[0].line, 2);
    CHECK_EQ(imp.first[0].why, CHIRP_W_LOCATION);
    CHECK_STR(imp.first[0].what, "0");
    CHECK_EQ(imp.first[2].line, 4);
    CHECK_STR(imp.first[2].what, "abc");
}

static void test_repeat_reason(void)
{
    static struct chirp_import imp;
    static struct chirp_rd rd;
    const char *t = "Location,Frequency\n7,146.52\n7,146.55\n";

    memset(&imp, 0, sizeof imp);
    chirp_rd_init(&rd, radio_can_tune, chirp_file_stage, &imp);
    chirp_rd_feed(&rd, t, (int)strlen(t));
    chirp_rd_end(&rd);
    CHECK_EQ(imp.taken, 1);
    CHECK_EQ(imp.ch[6].hz, 146520000);
    CHECK_EQ(imp.first[0].why, CHIRP_W_REPEAT);
    CHECK_EQ(imp.first[0].line, 3);
    CHECK_STR(imp.first[0].what, "7");
}

static void test_headers(void)
{
    CHECK_EQ(read_str(""), CHIRP_R_EMPTY);
    CHECK_EQ(read_str("\xEF\xBB\xBF"), CHIRP_R_EMPTY);
    CHECK_EQ(read_str("\r\n\n  \r\n"), CHIRP_R_EMPTY);
    /* Location must be first; Frequency must be there */
    CHECK_EQ(read_str("Name,Location,Frequency\nX,1,146.52\n"), CHIRP_R_NOTCHIRP);
    CHECK_EQ(n_rows, 0);
    CHECK_EQ(read_str("Location,Name\n1,X\n"), CHIRP_R_NOTCHIRP);
    CHECK_EQ(read_str("Loc,Name,Frequency\n1,X,146.52\n"), CHIRP_R_NOTCHIRP);
    /* not CHIRP's at all: the stock radio's or our own MEMORY.CSV */
    CHECK_EQ(read_str("# comment\nCH,FREQUENCY,MODE,NAME\n1,146.520000,FM,X\n"), CHIRP_R_NOTCHIRP);
    CHECK_EQ(read_str("CH,FREQUENCY,MODE,NAME\n1,146.520000,FM,X\n"), CHIRP_R_NOTCHIRP);
    /* case and blanks in the names are let by */
    CHECK_EQ(read_str("LOCATION , frequency\n1,146.52\n"), CHIRP_R_OK);
    CHECK_EQ(n_rows, 1);
    CHECK(rows[0].why == CHIRP_OK && rows[0].c.hz == 146520000 && rows[0].c.mode == RADIO_FM);
    /* blank lines before the header and between rows */
    CHECK_EQ(read_str("\n\nLocation,Frequency\n\n1,146.52\n\n2,146.55\n"), CHIRP_R_OK);
    CHECK_EQ(n_rows, 2);
    CHECK_EQ(rows[1].line, 7);
    /* a column twice: the first counts */
    CHECK_EQ(read_str("Location,Frequency,Frequency\n1,146.52,7.074\n"), CHIRP_R_OK);
    CHECK_EQ(rows[0].c.hz, 146520000);
    /* a row shorter than the header: the rest empty (no Mode: FM) */
    CHECK_EQ(read_str("Location,Frequency,Name,Mode\n1,146.52\n"), CHIRP_R_OK);
    CHECK(n_rows == 1 && rows[0].why == CHIRP_OK && rows[0].c.mode == RADIO_FM && !rows[0].c.name[0]);
    /* a row longer than the header: the rest ignored */
    CHECK_EQ(read_str("Location,Frequency\n1,146.52,USB,extra\n"), CHIRP_R_OK);
    CHECK(n_rows == 1 && rows[0].why == CHIRP_OK && rows[0].c.mode == RADIO_FM);
    /* the last row without a line end */
    CHECK_EQ(read_str("Location,Frequency\n1,146.52"), CHIRP_R_OK);
    CHECK_EQ(n_rows, 1);
    /* a header name longer than a field is kept: unknown */
    CHECK_EQ(read_str("Location,Frequency,AVeryLongColumnNameIndeedPastTheField\n1,146.52,x\n"), CHIRP_R_OK);
    CHECK_EQ(n_rows, 1);
}

/* CRLF, LF, CR alone; whole or a byte at a time: the same rows */
static void test_line_ends(void)
{
    static const char *const t[] = {
        "Location,Name,Frequency\r\n1,\"A\r\nB\",146.52\r\n2,C,7.074\r\n",
        "Location,Name,Frequency\n1,\"A\nB\",146.52\n2,C,7.074\n",
        "Location,Name,Frequency\r1,\"A\rB\",146.52\r2,C,7.074\r",
        "\xEF\xBB\xBFLocation,Name,Frequency\r\n1,\"A\r\nB\",146.52\r\n2,C,7.074",
    };

    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        for (int chunk = 0; chunk <= 3; chunk++) {
            CHECK_EQ(read_text(t[i], (int)strlen(t[i]), chunk), CHIRP_R_OK);
            CHECK_EQ(n_rows, 2);
            CHECK_STR(rows[0].c.name, "A B");          /* a line end in quotes: a space */
            CHECK_EQ(rows[0].line, 2);
            CHECK_EQ(rows[1].line, 4);                  /* the quoted line end counts */
            CHECK_EQ(rows[1].c.hz, 7074000);
            CHECK_STR(rows[1].c.name, "C");
        }
}

static void test_quoting(void)
{
    CHECK_EQ(read_str("Location,Name,Frequency\n"
                      "1,\"\",146.52\n"                  /* empty in quotes */
                      "2,\"a\"\"b\"\"\",146.52\n"        /* doubled quotes */
                      "3,ab\"c,146.52\n"                 /* a quote inside, unquoted: as it is */
                      "4,\"x\"y,146.52\n"                /* after the closing quote: on */
                      "5,\"  pad  \",146.52\n"           /* blanks in quotes: trimmed for the channel */
                      "6,\"unterminated,146.52\n"),
             CHIRP_R_OK);
    CHECK_EQ(n_rows, 6);
    CHECK_STR(rows[0].c.name, "");
    CHECK_STR(rows[1].c.name, "a\"b\"");
    CHECK_STR(rows[2].c.name, "ab\"c");
    CHECK_STR(rows[3].c.name, "xy");
    CHECK_STR(rows[4].c.name, "pad");
    /* the open quote takes the rest of the file into the name: no frequency */
    CHECK_EQ(rows[5].why, CHIRP_W_FREQ);
}

static void test_names(void)
{
    CHECK_EQ(read_str("Location,Name,Frequency\n"
                      "1,ABCDEFGHIJKLMNOP,146.52\n"      /* 16: kept whole */
                      "2,ABCDEFGHIJKLMNOPQ,146.52\n"     /* 17: cut */
                      "3,Caf\xC3\xA9,146.52\n"            /* UTF-8: left out */
                      "4,tab\there,146.52\n"
                      "5,ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789,146.52\n"),   /* past the field */
             CHIRP_R_OK);
    CHECK_STR(rows[0].c.name, "ABCDEFGHIJKLMNOP");
    CHECK_EQ(rows[0].drops, 0);
    CHECK_STR(rows[1].c.name, "ABCDEFGHIJKLMNOP");
    CHECK_EQ(rows[1].drops, CHIRP_DROP_NAME);
    CHECK_STR(rows[2].c.name, "Caf");
    CHECK_EQ(rows[2].drops, CHIRP_DROP_NAME);
    CHECK_STR(rows[3].c.name, "tabhere");
    CHECK_EQ(rows[3].drops, CHIRP_DROP_NAME);
    CHECK_STR(rows[4].c.name, "ABCDEFGHIJKLMNOP");
    CHECK_EQ(rows[4].drops, CHIRP_DROP_NAME);
}

static void test_limits(void)
{
    static char t[100 * 40 + 64];
    int n = format(t, sizeof t, "Location,Frequency,Name\r\n");

    for (int ch = 1; ch <= 101; ch++)
        n += format(t + n, (int)sizeof t - n, "%d,%d.%03d,CH%d\r\n", ch, 144 + ch / 50, ch % 1000, ch);
    CHECK_EQ(read_text(t, n, 7), CHIRP_R_OK);
    CHECK_EQ(n_rows, 101);
    for (int i = 0; i < 100; i++) {
        CHECK_EQ(rows[i].why, CHIRP_OK);
        CHECK_EQ(rows[i].ch, i);
    }
    CHECK_EQ(rows[100].why, CHIRP_W_LOCATION);
    /* a Location of many digits, and a frequency past the field */
    CHECK_EQ(read_str("Location,Frequency\n00000000000000000000000000000001,146.52\n"
                      "2,146.520000000000000000000000000000\n"), CHIRP_R_OK);
    CHECK_EQ(rows[0].why, CHIRP_W_LOCATION);
    CHECK_EQ(rows[1].why, CHIRP_W_FREQ);
    /* receive range edges (the fake coverage above) */
    CHECK_EQ(read_str("Location,Frequency,Mode\n1,0.030000,AM\n2,0.029999,AM\n3,199.999999,FM\n"
                      "4,200.000000,FM\n5,400.000000,FM\n6,470.000000,FM\n7,470.000001,FM\n"), CHIRP_R_OK);
    CHECK_EQ(rows[0].why, CHIRP_OK);
    CHECK_EQ(rows[1].why, CHIRP_W_RANGE);
    CHECK_EQ(rows[2].why, CHIRP_OK);
    CHECK_EQ(rows[3].why, CHIRP_W_RANGE);
    CHECK_EQ(rows[4].why, CHIRP_OK);
    CHECK_EQ(rows[5].why, CHIRP_OK);
    CHECK_EQ(rows[6].why, CHIRP_W_RANGE);
}

/* the columns' every documented spelling, and the D-STAR ones */
static void test_spellings(void)
{
    static const struct { const char *duplex, *tone, *skip; unsigned drops; } t[] = {
        { "", "", "", 0 },
        { "+", "", "", CHIRP_DROP_OFFSET }, { "-", "", "", CHIRP_DROP_OFFSET },
        { "split", "", "", CHIRP_DROP_OFFSET }, { "off", "", "", CHIRP_DROP_TXOFF },
        { "", "Tone", "", CHIRP_DROP_TONE }, { "", "TSQL", "", CHIRP_DROP_TONE },
        { "", "DTCS", "", CHIRP_DROP_TONE }, { "", "Cross", "", CHIRP_DROP_TONE },
        { "", "", "S", CHIRP_DROP_SKIP }, { "", "", "P", CHIRP_DROP_SKIP },
    };
    static const char *const cross[] = { "Tone->Tone", "Tone->DTCS", "DTCS->Tone", "->Tone", "->DTCS",
                                         "DTCS->", "DTCS->DTCS" };
    static const char *const pol[] = { "NN", "NR", "RN", "RR" };
    char text[256];

    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        for (unsigned k = 0; k < 7; k++) {
            format(text, sizeof text,
                   "Location,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,"
                   "RxDtcsCode,CrossMode,Skip,TStep,Power\n9,146.94,%s,0.6,%s,100.0,123.0,023,%s,047,%s,%s,12.50,High\n",
                   t[i].duplex, t[i].tone, pol[k % 4], cross[k], t[i].skip);
            CHECK_EQ(read_str(text), CHIRP_R_OK);
            CHECK(n_rows == 1 && rows[0].why == CHIRP_OK && rows[0].drops == t[i].drops);
        }
    /* D-STAR columns: any call, or a DV code not 0 */
    CHECK_EQ(read_str("Location,Frequency,Mode,URCALL,RPT1CALL,RPT2CALL,DVCODE\n"
                      "1,145.375,DV,,,,\n2,145.375,DV,CQCQCQ,,,\n3,145.375,DV,,N0CALL B,,\n"
                      "4,145.375,DV,,,N0CALL G,\n5,145.375,DV,,,,0\n6,145.375,DV,,,,00\n7,145.375,DV,,,,12\n"),
             CHIRP_R_OK);
    CHECK_EQ(rows[0].drops, 0);
    CHECK_EQ(rows[1].drops, CHIRP_DROP_DSTAR);
    CHECK_EQ(rows[2].drops, CHIRP_DROP_DSTAR);
    CHECK_EQ(rows[3].drops, CHIRP_DROP_DSTAR);
    CHECK_EQ(rows[4].drops, 0);
    CHECK_EQ(rows[5].drops, 0);
    CHECK_EQ(rows[6].drops, CHIRP_DROP_DSTAR);
    /* the reasons and drops have names */
    for (int w = 1; w < CHIRP_W_N; w++)
        CHECK(chirp_why_name(w)[0] != 0);
    for (int i = 0; i < CHIRP_DROPS; i++)
        CHECK(chirp_drop_name(i)[0] != 0);
}

/* ------------------------------------------------------------ writing */

/* CHIRP's documented header, in its order */
static void test_header_out(void)
{
    char t[300];

    CHECK(chirp_format_header(t, sizeof t) > 0);
    CHECK_STR(t, "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,"
                 "RxDtcsCode,CrossMode,Mode,TStep,Skip,Power,Comment,URCALL,RPT1CALL,RPT2CALL,DVCODE\r\n");
    CHECK_EQ(chirp_format_header(t, 50), -1);
}

/* each row has the header's 21 columns */
static int columns(const char *line)
{
    int n = 1, q = 0;

    for (; *line && *line != '\r'; line++) {
        if (*line == '"')
            q = !q;
        else if (*line == ',' && !q)
            n++;
    }
    return n;
}

static void test_round_trip(void)
{
    static struct mem_ch in[MEM_N];
    static char text[CHIRP_ROW_MAX * (MEM_N + 1)];
    static const char *const names[] = { "", "N0CALL", "A \"QUOTED\" ONE", " LEAD", "TRAIL ", "ABCDEFGHIJKLMNOP",
                                         "x;y=z", "#HASH" };
    static const uint32_t hz[] = { 146520000, 7074000, 30000, 199999999, 400000000, 470000000, 145375000,
                                   1840000, 50313000, 162550000 };
    int n = 0, len, k;

    n = chirp_format_header(text, sizeof text);
    for (int ch = 0; ch < MEM_N; ch++) {
        int mode = ch % RADIO_MODES;

        if (mode == RADIO_CWR)
            continue;                   /* the radio can't work CW-R: never exported back */
        in[ch].hz = hz[ch % 10] + (uint32_t)ch;
        if (!radio_can_tune(in[ch].hz))
            in[ch].hz = hz[ch % 10];
        in[ch].mode = (int8_t)mode;
        strcpy(in[ch].name, names[ch % 8]);
        k = chirp_format_row(text + n, (int)sizeof text - n, ch, &in[ch]);
        CHECK(k > 0 && k < CHIRP_ROW_MAX);
        CHECK_EQ(columns(text + n), 21);
        n += k;
    }
    len = n;
    CHECK_EQ(read_text(text, len, 13), CHIRP_R_OK);
    for (int i = 0; i < n_rows && i < ROWS_MAX; i++) {
        const struct chirp_row *r = &rows[i];
        char want[MEM_NAME + 1];
        int a = 0, b;

        CHECK_EQ(r->why, CHIRP_OK);
        CHECK_EQ(r->drops, 0);
        CHECK(r->ch >= 0 && r->ch < MEM_N);
        if (r->ch < 0 || r->ch >= MEM_N)
            continue;
        CHECK_EQ(r->c.hz, in[r->ch].hz);
        CHECK_EQ(r->c.mode, in[r->ch].mode);
        /* the name, but for the blanks at its ends, which the channel never keeps */
        b = (int)strlen(in[r->ch].name);
        while (in[r->ch].name[a] == ' ')
            a++;
        while (b > a && in[r->ch].name[b - 1] == ' ')
            b--;
        memcpy(want, in[r->ch].name + a, (unsigned)(b - a));
        want[b - a] = 0;
        CHECK_STR(r->c.name, want);
    }
    CHECK(n_rows > 80);
    CHECK_EQ(chirp_format_row(text, 20, 0, &in[0]), -1);
}

/* ------------------------------------------------------------ fuzzing */

static uint32_t seed = 12345;

static uint32_t rnd(void)
{
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static int sane_rows(void)
{
    for (int i = 0; i < n_rows && i < ROWS_MAX; i++) {
        const struct chirp_row *r = &rows[i];

        if (r->why < 0 || r->why >= CHIRP_W_N || r->line < 1 || r->what[CHIRP_WHAT] != 0)
            return 0;
        if (r->why == CHIRP_OK) {
            if (r->ch < 0 || r->ch >= MEM_N || !radio_can_tune(r->c.hz) || r->c.mode < 0 ||
                r->c.mode >= RADIO_MODES || r->c.mode == RADIO_CWR || strlen(r->c.name) > MEM_NAME)
                return 0;
            for (const char *p = r->c.name; *p; p++)
                if (*p < ' ' || *p > '~' || *p == ',')
                    return 0;
        }
    }
    return 1;
}

static void test_fuzz(void)
{
    static char buf[4096];
    int n = load_fixture("full.csv"), bad = 0;
    static const char alphabet[] = ",\"\r\n \t.0123456789+-SPLocationFrequencyNameModeFMDV\xEF\xBB\xBF\x00\xFF";

    memcpy(buf, file_buf, (unsigned)n);
    for (int round = 0; round < 3000; round++) {
        int len, edits = 1 + (int)(rnd() % 12);

        memcpy(buf, file_buf, (unsigned)n);
        len = n;
        for (int e = 0; e < edits; e++) {
            int at = (int)(rnd() % (unsigned)len);

            switch (rnd() % 4) {
            case 0: buf[at] = (char)rnd(); break;
            case 1: buf[at] = alphabet[rnd() % (sizeof alphabet - 1)]; break;
            case 2: if (len < (int)sizeof buf - 1) {
                        memmove(buf + at + 1, buf + at, (unsigned)(len - at));
                        buf[at] = alphabet[rnd() % (sizeof alphabet - 1)];
                        len++;
                    }
                    break;
            default: if (len > 1) {
                         memmove(buf + at, buf + at + 1, (unsigned)(len - at - 1));
                         len--;
                     }
            }
        }
        read_text(buf, len, 1 + (int)(rnd() % 600));
        bad += !sane_rows();
    }
    /* noise alone */
    for (int round = 0; round < 500; round++) {
        int len = (int)(rnd() % sizeof buf);

        for (int i = 0; i < len; i++)
            buf[i] = round & 1 ? (char)rnd() : alphabet[rnd() % (sizeof alphabet - 1)];
        if (round % 3 == 0 && len > 30)
            memcpy(buf, "Location,Frequency,Name,Mode\n", 29);
        read_text(buf, len, 1 + (int)(rnd() % 50));
        bad += !sane_rows();
    }
    CHECK_EQ(bad, 0);
}

/* ------------------------------------------------------------ the card */

static uint8_t image[16 << 20];
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f chirp.img; mkfs.vfat -C -F 16 chirp.img 16384 >/dev/null") ||
        !(fp = fopen("chirp.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, sizeof image, fp), sizeof image);
    fclose(fp);
    host_card(image, sizeof image);
    CHECK_EQ(fat_mount(), 0);
    CHECK(v.spc * 512 <= sizeof zeros);
    CHECK_EQ(fat_write(0, "IC-705", zeros, 512 * v.spc, 0x5B87, 0), 0);
    for (uint32_t i = 0; i < v.root_sectors * 512; i += 32) {
        uint8_t *e = image + v.root_lba * 512 + i;

        if (!memcmp(e, "IC-705     ", 11)) {
            e[11] = 0x10;
            e[28] = e[29] = e[30] = e[31] = 0;
        }
    }
    cache_valid = 0;
    CHECK_EQ(fat_find_in(0, "IC-705", 1, &cluster, &size), 0);
    ic705_dir = cluster;
}

static void put_file(const char *text, int n)
{
    static uint8_t aligned[64 * 1024] __attribute__((aligned(4)));

    memcpy(aligned, text, (unsigned)n);
    CHECK_EQ(fat_done(fat_write(ic705_dir, CHIRP_FILE, aligned, (uint32_t)n, 0x5B87, 0)), 0);
}

static int run_job(void)
{
    CHECK_EQ(chirp_file_state(), CHIRP_F_BUSY);
    chirp_file_poll();
    return chirp_file_state();
}

static void test_card(void)
{
    const struct chirp_import *imp;
    struct mem_ch c;
    char t[64];
    size_t heap = host_heap_used;
    int n;

    make_card();
    for (int ch = 0; ch < MEM_N; ch++)
        memory_put(ch, 0);
    CHECK_STR(chirp_file_path(), "\\IC-705\\CHIRP.CSV");

    /* no file */
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_NOFILE);
    CHECK(chirp_file_import_list() == 0);
    chirp_file_done();
    CHECK_EQ(host_heap_used, heap);

    /* the full fixture: staged, nothing changed until applied */
    memory_put(0, &(struct mem_ch){ 7074000, RADIO_USB, "OLD" });
    memory_put(49, &(struct mem_ch){ 7074000, RADIO_USB, "KEPT" });
    n = load_fixture("full.csv");
    put_file(file_buf, n);
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_READ);
    CHECK(host_heap_used > heap);
    CHECK((imp = chirp_file_import_list()) != 0);
    if (imp) {
        CHECK_EQ(imp->taken, 13);
        CHECK_EQ(imp->skipped, 0);
        CHECK_EQ(imp->drops[0], 4);             /* offset: 2, 3, 4, 11 */
        CHECK_EQ(imp->drops[1], 1);             /* TX off: 5 */
        CHECK_EQ(imp->drops[2], 9);             /* tone: 2-10 */
        CHECK_EQ(imp->drops[3], 2);             /* skip: 3, 4 */
        CHECK_EQ(imp->drops[4], 1);             /* D-STAR: 11 */
        CHECK_EQ(imp->drops[6], 1);             /* narrow: 3 */
        chirp_file_ranges(t, sizeof t, imp);
        CHECK_STR(t, "1-12, 100");
    }
    CHECK(memory_get(0, &c) && c.hz == 7074000);    /* not yet */
    CHECK(!memory_get(1, &c));
    CHECK_EQ(chirp_file_apply(), 13);
    CHECK_EQ(chirp_file_state(), CHIRP_F_IDLE);
    CHECK_EQ(host_heap_used, heap);
    CHECK(memory_get(0, &c) && c.hz == 146520000 && c.mode == RADIO_FM);
    CHECK_STR(c.name, "N0CALL");
    CHECK(memory_get(99, &c) && c.hz == 446500000);
    CHECK(memory_get(49, &c) && c.hz == 7074000);   /* not in the file: kept */
    CHECK_STR(c.name, "KEPT");

    /* cancelled: nothing changes, the heap given back */
    put_file("Location,Frequency\r\n50,146.55\r\n", 31);
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_READ);
    chirp_file_done();
    CHECK_EQ(host_heap_used, heap);
    CHECK(memory_get(49, &c) && c.hz == 7074000);
    CHECK_EQ(chirp_file_apply(), 0);

    /* done while the job waits: its outcome let go */
    chirp_file_import();
    chirp_file_done();
    CHECK_EQ(run_job(), CHIRP_F_IDLE);
    CHECK_EQ(host_heap_used, heap);

    /* not CHIRP's; empty */
    put_file("CH,FREQUENCY,MODE,NAME\r\n1,146.52,FM,X\r\n", 39);
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_NOTCHIRP);
    chirp_file_done();
    put_file("", 0);
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_EMPTY);
    chirp_file_done();
    CHECK_EQ(host_heap_used, heap);

    /* a file of many sectors and clusters, a row across each sector's end */
    {
        static char big[60000];
        int len = format(big, sizeof big, "Location,Name,Frequency,Mode,Comment\r\n");

        for (int i = 0; len < (int)sizeof big - 200; i++)
            len += format(big + len, (int)sizeof big - len, "%d,ROW %d,146.%03d,FM,padding padding padding\r\n",
                          i % 120 + 1, i, i % 1000);
        put_file(big, len);
        chirp_file_import();
        CHECK_EQ(run_job(), CHIRP_F_READ);
        imp = chirp_file_import_list();
        CHECK(imp && imp->taken == MEM_N && imp->rows > 900);
        CHECK(imp && imp->skipped == imp->rows - MEM_N);
        CHECK(imp && imp->ch[99].hz == 146099000);
        chirp_file_done();
    }

    /* too big */
    {
        static char huge[CHIRP_FILE_MAX + 2];

        memset(huge, 'x', sizeof huge);
        memcpy(huge, "Location,Frequency\n", 19);
        CHECK_EQ(fat_done(fat_write(ic705_dir, CHIRP_FILE, (const uint8_t *)huge, sizeof huge - 1, 0x5B87, 0)), 0);
        chirp_file_import();
        CHECK_EQ(run_job(), CHIRP_F_BIG);
        chirp_file_done();
        CHECK_EQ(host_heap_used, heap);
    }

    /* no heap: refused, nothing changes */
    host_heap_largest = 1000;
    put_file("Location,Frequency\r\n1,146.55\r\n", 30);
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_NOMEM);
    chirp_file_done();
    chirp_file_export(1);
    CHECK_EQ(run_job(), CHIRP_F_NOMEM);
    chirp_file_done();
    host_heap_largest = (size_t)-1;
    CHECK_EQ(host_heap_full, 0);
    CHECK(memory_get(0, &c) && c.hz == 146520000);

    /* EXPORT: never over a file without being asked */
    chirp_file_export(0);
    CHECK_EQ(run_job(), CHIRP_F_EXISTS);
    chirp_file_done();
    {
        uint32_t cl, sz;

        CHECK_EQ(fat_find_in(ic705_dir, CHIRP_FILE, 0, &cl, &sz), 0);
        CHECK_EQ(sz, 30);                       /* the last one put there */
    }
    chirp_file_export(1);
    CHECK_EQ(run_job(), CHIRP_F_WROTE);
    CHECK_EQ(chirp_file_exported(), 14);        /* 13 imported, 1 kept */
    chirp_file_done();
    CHECK_EQ(host_heap_used, heap);

    /* and back: the same channels */
    {
        static struct mem_ch before[MEM_N];

        for (int ch = 0; ch < MEM_N; ch++)
            memory_get(ch, &before[ch]);
        for (int ch = 0; ch < MEM_N; ch++)
            memory_put(ch, 0);
        chirp_file_import();
        CHECK_EQ(run_job(), CHIRP_F_READ);
        imp = chirp_file_import_list();
        CHECK(imp && imp->taken == 14 && imp->skipped == 0);
        for (int i = 0; imp && i < CHIRP_DROPS; i++)
            CHECK_EQ(imp->drops[i], 0);
        CHECK_EQ(chirp_file_apply(), 14);
        for (int ch = 0; ch < MEM_N; ch++) {
            CHECK(memory_get(ch, &c) == (before[ch].hz != 0));
            CHECK_EQ(c.hz, before[ch].hz);
            if (before[ch].hz) {
                CHECK_EQ(c.mode, before[ch].mode);
                CHECK_STR(c.name, before[ch].name);
            }
        }
    }

    /* with \SHACKBOX\CONFIG (sd_paths.h): \IC-705's used while it is
     * there (not moved), else CONFIG, the panel saying which */
    {
        static const char head[12] __attribute__((aligned(4))) = "Location\r\n";
        uint32_t home, cfg, cl, sz;

        CHECK_EQ(fat_mkdir(0, SDP_NEW_HOME, 0x5B87, 0, &home), 0);
        CHECK_EQ(fat_mkdir(home, SDP_D_CONFIG, 0x5B87, 0, &cfg), 0);
        CHECK_EQ(fat_done(fat_write(ic705_dir, CHIRP_FILE, (const uint8_t *)head, 10, 0x5B87, 0)), 0);
        CHECK_EQ(chirp_file_dir(), ic705_dir);
        CHECK_STR(chirp_file_path(), "\\IC-705\\CHIRP.CSV");
        CHECK_EQ(fat_done(fat_delete(ic705_dir, CHIRP_FILE)), 0);
        CHECK_EQ(chirp_file_dir(), cfg);
        CHECK_STR(chirp_file_path(), "\\SHACKBOX\\CONFIG\\CHIRP.CSV");
        chirp_file_export(1);
        CHECK_EQ(run_job(), CHIRP_F_WROTE);
        chirp_file_done();
        CHECK_EQ(fat_find_in(cfg, CHIRP_FILE, 0, &cl, &sz), 0);
        CHECK_EQ(fat_find_in(ic705_dir, CHIRP_FILE, 0, &cl, &sz), E_NOFILE);
    }

    /* no card */
    ic705_dir = 0;
    chirp_file_import();
    CHECK_EQ(run_job(), CHIRP_F_NOCARD);
    chirp_file_done();
    chirp_file_export(1);
    CHECK_EQ(run_job(), CHIRP_F_NOCARD);
    chirp_file_done();
}

static int has_end(const char *s, const char *end)
{
    size_t a = strlen(s), b = strlen(end);

    return a >= b && !strcmp(s + a - b, end);
}

static void test_ranges(void)
{
    static struct chirp_import imp;
    char t[64];

    memset(&imp, 0, sizeof imp);
    chirp_file_ranges(t, sizeof t, &imp);
    CHECK_STR(t, "");
    imp.set[0] = imp.set[2] = imp.set[3] = imp.set[4] = imp.set[99] = 1;
    chirp_file_ranges(t, sizeof t, &imp);
    CHECK_STR(t, "1, 3-5, 100");
    memset(imp.set, 0, sizeof imp.set);
    for (int ch = 0; ch < MEM_N; ch += 2)
        imp.set[ch] = 1;
    chirp_file_ranges(t, 24, &imp);
    CHECK(strlen(t) < 24);
    CHECK(has_end(t, "..."));
}

int main(void)
{
    test_mhz();
    test_modes();
    test_full_fixture();
    test_reordered_fixture();
    test_bad_fixture();
    test_repeat_reason();
    test_headers();
    test_line_ends();
    test_quoting();
    test_names();
    test_limits();
    test_spellings();
    test_header_out();
    test_round_trip();
    test_fuzz();
    test_ranges();
    test_card();
    return check_done("test_chirp_csv");
}
