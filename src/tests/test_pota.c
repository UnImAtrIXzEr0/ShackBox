/* pota.c: references, the dupe rules and the count (across UTC midnight
 * too), ADIF out and back, the card's names, the self-spot queue's lines.
 * Calls are N0CALL-style placeholders, references made up. */
#include "host.h"
#include "lib.h"
#include "../app/pota.c"

/* what the C library would give; lib.h stands in for string.h here */
static const char *find(const char *s, const char *w)
{
    int n = (int)strlen(w);

    for (; *s; s++)
        if (!strncmp(s, w, n))
            return s;
    return 0;
}

static void append(char *d, const char *s)
{
    strcpy(d + strlen(d), s);
}

static int to_int(const char *s)
{
    int v = 0;

    while (*s >= '0' && *s <= '9')
        v = v * 10 + *s++ - '0';
    return v;
}

static void references(void)
{
    char t[POTA_REF_MAX + 1];

    /* POTA: the old and the new prefixes, four or five digits */
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-1234", t), 1);
    CHECK_STR(t, "US-1234");
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, " k-1234 ", t), 1);
    CHECK_STR(t, "K-1234");
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "VE-0001", t), 1);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-10012", t), 1);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "9A-0123", t), 1);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-123", t), 0);       /* three digits */
    CHECK_STR(t, "");
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-123456", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "12-1234", t), 0);      /* no letter */
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "ABCDE-1234", t), 0);   /* prefix too long */
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US1234", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-12A4", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-1234 X", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, 0, t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "W1/AM-001", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_POTA, "US-1234US-1234US-1234", t), 0);   /* too long */
    /* SOTA */
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "w1/am-001", t), 1);
    CHECK_STR(t, "W1/AM-001");
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "G/LD-001", t), 1);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "VK3/VC-012", t), 1);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "W7W/KG-001", t), 1);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "W1/AM-01", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "W1/AMX-001", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "W1-AM-001", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "/AM-001", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "W1/12-001", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_SOTA, "US-1234", t), 0);
    CHECK_EQ(pota_ref_valid(POTA_PROG_NONE, "US-1234", t), 0);
    CHECK_EQ(pota_ref_prog("US-1234"), POTA_PROG_POTA);
    CHECK_EQ(pota_ref_prog("W1/AM-001"), POTA_PROG_SOTA);
    CHECK_EQ(pota_ref_prog("FN31"), POTA_PROG_NONE);
}

static struct pota_qso qso(const char *call, uint32_t date, uint32_t time, uint32_t hz, const char *mode,
                           int prog, const char *ref)
{
    struct pota_qso q;

    memset(&q, 0, sizeof q);
    format(q.call, sizeof q.call, "%s", call);
    q.date = date;
    q.time = time;
    q.hz = hz;
    format(q.mode, sizeof q.mode, "%s", mode);
    q.my_prog = prog;
    format(q.my_ref, sizeof q.my_ref, "%s", ref);
    return q;
}

static struct pota_log lg;

static void add(struct pota_qso q)
{
    CHECK_EQ(pota_log_add(&lg, &q), 0);
}

static void pota_counting(void)
{
    struct pota_qso q;

    memset(&lg, 0, sizeof lg);
    add(qso("N0CALL", 20261216, 235500, 14062000, "CW", POTA_PROG_POTA, "US-1234"));
    add(qso("N1CALL", 20261216, 235800, 14062000, "CW", POTA_PROG_POTA, "US-1234"));
    /* after midnight UTC: a new day, so N0CALL counts again, the day before stays two */
    add(qso("N0CALL", 20261217, 1000, 14062000, "CW", POTA_PROG_POTA, "US-1234"));
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "US-1234", 20261216), 2);
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "US-1234", 20261217), 1);
    /* the same band and mode again: a dupe, not counted */
    q = qso("n0call", 20261217, 2000, 14070000, "CW", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_is_dupe(&lg, POTA_PROG_POTA, &q), 1);
    add(q);
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "US-1234", 20261217), 1);
    /* another band, another mode: each counts (POTA's rule: the mode as logged) */
    q = qso("N0CALL", 20261217, 3000, 7030000, "CW", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_is_dupe(&lg, POTA_PROG_POTA, &q), 0);
    add(q);
    add(qso("N0CALL", 20261217, 4000, 14250000, "SSB", POTA_PROG_POTA, "US-1234"));
    add(qso("N0CALL", 20261217, 4100, 14074000, "FT8", POTA_PROG_POTA, "US-1234"));
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "US-1234", 20261217), 4);
    /* another park the same day: its own count */
    add(qso("N0CALL", 20261217, 5000, 14062000, "CW", POTA_PROG_POTA, "US-5678"));
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "US-5678", 20261217), 1);
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "us-1234", 20261217), 4);
    CHECK_EQ(pota_count(&lg, POTA_PROG_SOTA, "US-1234", 20261217), 0);
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "", 20261217), 0);
    /* ten different calls make an activation */
    memset(&lg, 0, sizeof lg);
    for (int i = 0; i < POTA_NEED; i++) {
        char c[8];

        format(c, sizeof c, "N%dCALL", i);
        add(qso(c, 20261217, 120000 + i, 14062000, "CW", POTA_PROG_POTA, "US-1234"));
    }
    CHECK_EQ(pota_count(&lg, POTA_PROG_POTA, "US-1234", 20261217), POTA_NEED);
}

static void sota_counting(void)
{
    struct pota_qso q;

    memset(&lg, 0, sizeof lg);
    add(qso("N0CALL", 20261217, 100000, 14062000, "CW", POTA_PROG_SOTA, "W1/AM-001"));
    /* the same station on another band or mode: still one station */
    q = qso("N0CALL", 20261217, 101000, 7032000, "CW", POTA_PROG_SOTA, "W1/AM-001");
    CHECK_EQ(pota_is_dupe(&lg, POTA_PROG_SOTA, &q), 1);
    add(q);
    add(qso("N0CALL", 20261217, 102000, 146520000, "FM", POTA_PROG_SOTA, "W1/AM-001"));
    add(qso("N1CALL", 20261217, 103000, 146520000, "FM", POTA_PROG_SOTA, "W1/AM-001"));
    add(qso("N2CALL", 20261217, 235959, 146520000, "FM", POTA_PROG_SOTA, "W1/AM-001"));
    CHECK_EQ(pota_count(&lg, POTA_PROG_SOTA, "W1/AM-001", 20261217), 3);
    /* past midnight UTC: the next day starts at none */
    add(qso("N3CALL", 20261218, 0, 146520000, "FM", POTA_PROG_SOTA, "W1/AM-001"));
    CHECK_EQ(pota_count(&lg, POTA_PROG_SOTA, "W1/AM-001", 20261217), 3);
    CHECK_EQ(pota_count(&lg, POTA_PROG_SOTA, "W1/AM-001", 20261218), 1);
    add(qso("N4CALL", 20261217, 235959, 146520000, "FM", POTA_PROG_SOTA, "W1/AM-001"));
    CHECK_EQ(pota_count(&lg, POTA_PROG_SOTA, "W1/AM-001", 20261217), SOTA_NEED);
}

static void bad_records(void)
{
    struct pota_qso q;

    memset(&lg, 0, sizeof lg);
    q = qso("N0", 20261217, 100000, 14062000, "CW", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_log_add(&lg, &q), -2);
    q = qso("N0CALL", 20261317, 100000, 14062000, "CW", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_log_add(&lg, &q), -2);
    q = qso("N0CALL", 20261217, 246000, 14062000, "CW", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_log_add(&lg, &q), -2);
    q = qso("N0CALL", 20261217, 100000, 14062000, "", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_log_add(&lg, &q), -2);
    q = qso("N0-CALL", 20261217, 100000, 14062000, "CW", POTA_PROG_POTA, "US-1234");
    CHECK_EQ(pota_log_add(&lg, &q), -2);
    CHECK_EQ(lg.n, 0);
    q = qso("N0CALL/P", 20261217, 100000, 14062000, "CW", POTA_PROG_POTA, "US-1234");
    for (int i = 0; i < POTA_LOG_N; i++)
        CHECK_EQ(pota_log_add(&lg, &q), 0);
    CHECK_EQ(pota_log_add(&lg, &q), -1);
    CHECK_EQ(lg.n, POTA_LOG_N);
}

static void band_names(void)
{
    CHECK_STR(pota_band(14062000), "20M");
    CHECK_STR(pota_band(7000000), "40M");
    CHECK_STR(pota_band(146520000), "2M");
    CHECK_STR(pota_band(440000000), "70CM");
    CHECK_STR(pota_band(15000000), "");
    CHECK_STR(pota_band(0), "");
}

/* the value of field @name in record text @rec, "" none */
static const char *field_of(const char *rec, const char *name)
{
    static char v[64];
    char tag[32];
    const char *p;
    int n;

    v[0] = 0;
    format(tag, sizeof tag, "<%s:", name);
    p = find(rec, tag);
    if (!p)
        return v;
    n = to_int(p + strlen(tag));
    p = strchr(p, '>') + 1;
    for (int i = 0; i < n && i < (int)sizeof v - 1; i++)
        v[i] = p[i], v[i + 1] = 0;
    return v;
}

static void adif(void)
{
    char file[4096], rec[POTA_ADIF_REC_MAX];
    struct pota_qso a, b, c, d, back;
    int n, at = 0;

    n = pota_adif_header(file, sizeof file);
    CHECK(n > 0);
    CHECK(find(file, "<EOH>") != 0);
    CHECK_STR(field_of(file, "ADIF_VER"), "3.1.4");
    CHECK_EQ(pota_adif_header(file, 10), -1);

    a = qso("N0CALL", 20261217, 141500, 14062500, "CW", POTA_PROG_POTA, "US-1234");
    format(a.rst_sent, sizeof a.rst_sent, "599");
    format(a.rst_rcvd, sizeof a.rst_rcvd, "579");
    CHECK(pota_adif_record(rec, sizeof rec, &a, "N9CALL") > 0);
    CHECK_STR(field_of(rec, "CALL"), "N0CALL");
    CHECK_STR(field_of(rec, "QSO_DATE"), "20261217");
    CHECK_STR(field_of(rec, "TIME_ON"), "141500");
    CHECK_STR(field_of(rec, "BAND"), "20M");
    CHECK_STR(field_of(rec, "FREQ"), "14.062500");
    CHECK_STR(field_of(rec, "MODE"), "CW");
    CHECK_STR(field_of(rec, "MY_SIG"), "POTA");
    CHECK_STR(field_of(rec, "MY_SIG_INFO"), "US-1234");
    CHECK_STR(field_of(rec, "MY_POTA_REF"), "US-1234");
    CHECK_STR(field_of(rec, "STATION_CALLSIGN"), "N9CALL");
    CHECK(find(rec, "<SIG:") == 0);
    CHECK(find(rec, "SOTA_REF") == 0);
    CHECK(find(rec, "<EOR>\n") != 0);
    append(file, rec);

    b = qso("N1CALL", 20261217, 142000, 146520000, "FM", POTA_PROG_SOTA, "W1/AM-001");
    CHECK(pota_adif_record(rec, sizeof rec, &b, "N9CALL") > 0);
    CHECK_STR(field_of(rec, "MY_SOTA_REF"), "W1/AM-001");
    CHECK(find(rec, "MY_SIG") == 0);
    append(file, rec);

    /* hunted: their references */
    c = qso("N2CALL", 20261217, 143000, 14074000, "FT4", POTA_PROG_NONE, "");
    c.their_prog = POTA_PROG_POTA;
    format(c.their_ref, sizeof c.their_ref, "VE-0001");
    CHECK(pota_adif_record(rec, sizeof rec, &c, "") > 0);
    CHECK_STR(field_of(rec, "SIG"), "POTA");
    CHECK_STR(field_of(rec, "SIG_INFO"), "VE-0001");
    CHECK_STR(field_of(rec, "MODE"), "MFSK");
    CHECK_STR(field_of(rec, "SUBMODE"), "FT4");
    CHECK(find(rec, "STATION_CALLSIGN") == 0);
    CHECK(find(rec, "MY_SIG") == 0);
    append(file, rec);
    d = qso("N3CALL", 20261217, 144000, 7032000, "CW", POTA_PROG_NONE, "");
    d.their_prog = POTA_PROG_SOTA;
    format(d.their_ref, sizeof d.their_ref, "G/LD-001");
    CHECK(pota_adif_record(rec, sizeof rec, &d, "N9CALL") > 0);
    CHECK_STR(field_of(rec, "SOTA_REF"), "G/LD-001");
    append(file, rec);
    CHECK_EQ(pota_adif_record(rec, 20, &d, "N9CALL"), -1);
    {
        struct pota_qso e = qso("N4CALL", 20261217, 145000, 145500000, "DMR", POTA_PROG_POTA, "US-1234");

        CHECK(pota_adif_record(rec, sizeof rec, &e, "N9CALL") > 0);
        CHECK_STR(field_of(rec, "MODE"), "DIGITALVOICE");
        CHECK_STR(field_of(rec, "SUBMODE"), "DMR");
    }

    /* read back: the same contacts */
    n = (int)strlen(file);
    CHECK_EQ(pota_adif_next(file, n, &at, &back), 1);
    CHECK_STR(back.call, "N0CALL");
    CHECK_EQ(back.date, 20261217);
    CHECK_EQ(back.time, 141500);
    CHECK_EQ(back.hz, 14062500);
    CHECK_STR(back.mode, "CW");
    CHECK_STR(back.rst_sent, "599");
    CHECK_STR(back.rst_rcvd, "579");
    CHECK_EQ(back.my_prog, POTA_PROG_POTA);
    CHECK_STR(back.my_ref, "US-1234");
    CHECK_EQ(back.their_prog, POTA_PROG_NONE);
    CHECK_EQ(pota_adif_next(file, n, &at, &back), 1);
    CHECK_EQ(back.my_prog, POTA_PROG_SOTA);
    CHECK_STR(back.my_ref, "W1/AM-001");
    CHECK_EQ(back.hz, 146520000);
    CHECK_EQ(pota_adif_next(file, n, &at, &back), 1);
    CHECK_STR(back.mode, "FT4");        /* SUBMODE wins */
    CHECK_EQ(back.their_prog, POTA_PROG_POTA);
    CHECK_STR(back.their_ref, "VE-0001");
    CHECK_EQ(pota_adif_next(file, n, &at, &back), 1);
    CHECK_EQ(back.their_prog, POTA_PROG_SOTA);
    CHECK_STR(back.their_ref, "G/LD-001");
    CHECK_EQ(pota_adif_next(file, n, &at, &back), 0);
    CHECK_EQ(at, n);

    /* broken text: ends, never past the end */
    {
        static const char *bad[] = {
            "<CALL:40>N0CALL<EOR>", "<CALL:6", "<CALL", "<", "<CALL:6>N0CA", "<EOR><EOR>",
            "<call:6>n0call <qso_date:8>20261217 <time_on:4>1415 <mode:2>cw <eor>",
        };
        for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            int k = 0, got = 0, len = (int)strlen(bad[i]);

            while (pota_adif_next(bad[i], len, &k, &back) && got < 10)
                got++;
            CHECK(k <= len);
            CHECK_EQ(got, i == 6);
        }
        at = 0;
        CHECK_EQ(pota_adif_next(bad[6], (int)strlen(bad[6]), &at, &back), 1);
        CHECK_STR(back.call, "N0CALL");
        CHECK_EQ(back.time, 141500);
        CHECK_STR(back.mode, "CW");
        CHECK_EQ(pota_qso_ok(&back), 0);
    }
}

static void fuzz_adif(void)
{
    char buf[512];
    uint32_t seed = 12345;
    struct pota_qso q;

    for (int round = 0; round < 20000; round++) {
        int n = 0, at = 0, recs = 0;

        while (n < 300) {
            seed = seed * 1103515245u + 12345u;
            buf[n++] = "<>:EORCALL0123456789 \n"[(seed >> 16) % 22];
        }
        n = (int)((seed >> 8) % 300);
        while (pota_adif_next(buf, n, &at, &q) && recs < 400) {
            recs++;
            CHECK(at <= n);
        }
        if (at > n || recs >= 400) {
            CHECK(0);
            break;
        }
    }
    /* a good file with bytes changed: every record read stays in bounds,
     * and the reader always ends */
    {
        static const char good[] =
            "ShackBox\n<ADIF_VER:5>3.1.4 <EOH>\n"
            "<CALL:6>N0CALL <QSO_DATE:8>20261217 <TIME_ON:6>141500 <FREQ:9>14.062500 "
            "<MODE:2>CW <MY_SIG:4>POTA <MY_SIG_INFO:7>US-1234 <EOR>\n"
            "<CALL:6>N1CALL <QSO_DATE:8>20261217 <TIME_ON:6>141600 <FREQ:10>146.520000 "
            "<MODE:2>FM <MY_SOTA_REF:9>W1/AM-001 <SOTA_REF:8>G/LD-001 <EOR>\n";
        int whole = (int)sizeof good - 1, ok = 0;

        for (int round = 0; round < 20000; round++) {
            int at = 0, recs = 0, n = whole;

            memcpy(buf, good, whole);
            for (int k = 0; k < 1 + round % 6; k++) {
                seed = seed * 1103515245u + 12345u;
                buf[(seed >> 8) % whole] = (char)(seed >> 24);
            }
            if (round % 3 == 0)
                n = (int)((seed >> 4) % whole);
            while (pota_adif_next(buf, n, &at, &q) && recs < 10) {
                recs++;
                if (strlen(q.call) > POTA_CALL_MAX || strlen(q.my_ref) > POTA_REF_MAX ||
                    strlen(q.mode) > POTA_MODE_MAX)
                    break;
            }
            ok += at <= n && recs <= 3;    /* a broken <EOH> makes the header one */
        }
        CHECK_EQ(ok, 20000);
    }
}

static void names(void)
{
    char t[16];

    CHECK_EQ(pota_file_name(t, sizeof t, 20261217, 0), 0);
    CHECK_STR(t, "A261217A.ADI");
    CHECK_EQ(pota_file_name(t, sizeof t, 20261217, 25), 0);
    CHECK_STR(t, "A261217Z.ADI");
    CHECK_EQ(pota_file_name(t, sizeof t, 20261217, -1), 0);
    CHECK_STR(t, "H261217.ADI");
    CHECK_EQ(pota_file_name(t, sizeof t, 20261217, 26), -1);
    CHECK_EQ(pota_file_name(t, sizeof t, 19991231, 0), -1);
    CHECK_EQ(pota_file_name(t, 8, 20261217, 0), -1);
}

static void queue(void)
{
    struct pota_selfspot s, back;
    char line[128];
    int n;

    memset(&s, 0, sizeof s);
    s.prog = POTA_PROG_POTA;
    strcpy(s.ref, "us-1234");
    s.hz = 14062500;
    strcpy(s.mode, "CW");
    s.date = 20261217;
    s.time = 141500;
    strcpy(s.comment, "qrv now");
    n = pota_queue_line(line, sizeof line, &s);
    CHECK(n > 0);
    CHECK_STR(line, "POTA US-1234 14062.5 CW 20261217 141500 QRV NOW\n");
    CHECK_EQ(pota_queue_parse(line, n - 1, &back), 0);
    CHECK_EQ(back.prog, POTA_PROG_POTA);
    CHECK_STR(back.ref, "US-1234");
    CHECK_EQ(back.hz, 14062500);
    CHECK_STR(back.mode, "CW");
    CHECK_EQ(back.date, 20261217);
    CHECK_EQ(back.time, 141500);
    CHECK_STR(back.comment, "QRV NOW");
    s.prog = POTA_PROG_SOTA;
    strcpy(s.ref, "W1/AM-001");
    s.hz = 146520000;
    strcpy(s.mode, "FM");
    s.comment[0] = 0;
    n = pota_queue_line(line, sizeof line, &s);
    CHECK_STR(line, "SOTA W1/AM-001 146520.0 FM 20261217 141500 \n");
    CHECK_EQ(pota_queue_parse(line, n - 1, &back), 0);
    CHECK_EQ(back.hz, 146520000);
    /* refused */
    strcpy(s.ref, "US-1234");               /* not a summit */
    CHECK_EQ(pota_queue_line(line, sizeof line, &s), -1);
    strcpy(s.ref, "W1/AM-001");
    strcpy(s.mode, "F M");
    CHECK_EQ(pota_queue_line(line, sizeof line, &s), -1);
    strcpy(s.mode, "FM");
    CHECK_EQ(pota_queue_line(line, 20, &s), -1);
    CHECK_EQ(pota_queue_parse("", 0, &back), -1);
    CHECK_EQ(pota_queue_parse("WWFF X 1 CW 20261217 141500", 27, &back), -1);
    CHECK_EQ(pota_queue_parse("POTA US-1234 abc CW 20261217 141500", 35, &back), -1);
    CHECK_EQ(pota_queue_parse("POTA US-1234 14062", 18, &back), -1);
}

int main(void)
{
    references();
    pota_counting();
    sota_counting();
    bad_records();
    band_names();
    adif();
    fuzz_adif();
    names();
    queue();
    return check_done("test_pota");
}
