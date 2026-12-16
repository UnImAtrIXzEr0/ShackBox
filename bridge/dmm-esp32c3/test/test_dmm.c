/*
 * Host tests for dmm_core. Plain C99, no framework:
 *     make -C bridge/dmm-esp32c3/test
 *
 * The meter frames are hand-built from the protocol descriptions by
 * make_vectors.py (independent of the C decoder); the UNI-T command bytes
 * are the literal bytes given in libreble/multimeter's notes. No frame
 * here was captured from a real meter. See docs/PROVENANCE.md.
 *
 * SPDX-License-Identifier: MIT
 */
#include "dmm_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass, g_fail;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (cond) {                                                        \
            g_pass++;                                                      \
        } else {                                                           \
            g_fail++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                  \
    } while (0)

#define CHECK_STR(got, want)                                               \
    do {                                                                   \
        if (strcmp((got), (want)) == 0) {                                  \
            g_pass++;                                                      \
        } else {                                                           \
            g_fail++;                                                      \
            printf("FAIL %s:%d:\n  got  \"%s\"\n  want \"%s\"\n", __FILE__, \
                   __LINE__, (got), (want));                               \
        }                                                                  \
    } while (0)

static size_t unhex(const char *s, uint8_t *out, size_t cap)
{
    size_t n = 0;
    while (*s && n < cap) {
        while (*s == ' ')
            s++;
        if (!*s)
            break;
        unsigned v;
        if (sscanf(s, "%2x", &v) != 1)
            break;
        out[n++] = (uint8_t)v;
        s += 2;
    }
    return n;
}

/* ---- DMM1 grammar check (independent of the formatter) ------------------ */

static int in_list(const char *s, size_t n, const char *const *list)
{
    for (; *list; list++)
        if (strlen(*list) == n && memcmp(*list, s, n) == 0)
            return 1;
    return 0;
}

static int is_decimal(const char *s, size_t n)
{
    size_t i = 0, digits = 0, dots = 0;
    if (n && s[0] == '-')
        i = 1;
    for (; i < n; i++) {
        if (s[i] == '.') {
            if (dots++ || !digits)
                return 0;
        } else if (s[i] >= '0' && s[i] <= '9') {
            digits++;
        } else {
            return 0;
        }
    }
    return digits > 0 && s[n - 1] != '.';
}

/* Returns 1 if line is a valid DMM1 answer. */
static int valid_line(const char *line)
{
    static const char *const FNS[] = {"VDC", "VAC", "ADC", "AAC", "OHM",
                                      "CAP", "HZ", "DUTY", "TEMPC", "TEMPF",
                                      "DIODE", "CONT", "NCV", "OTHER", NULL};
    static const char *const UNITS[] = {"V", "mV", "A", "mA", "uA", "ohm",
                                        "kohm", "Mohm", "nF", "uF", "mF",
                                        "Hz", "kHz", "MHz", "%", "C", "F",
                                        NULL};
    static const char *const FLAGS[] = {"AUTO", "HOLD", "REL", "MIN", "MAX",
                                        "LOWBAT", NULL};
    static const char *const WHY[] = {"no-meter", "stale", "error", NULL};
    size_t n = strlen(line);
    if (n == 0 || n > DMM_LINE_MAX || line[n - 1] != '\n')
        return 0;
    for (size_t i = 0; i + 1 < n; i++)
        if (line[i] < 0x20 || line[i] > 0x7E)
            return 0;
    char buf[DMM_LINE_MAX + 1];
    memcpy(buf, line, n - 1);
    buf[n - 1] = 0;
    char *tok[8];
    int nt = 0;
    for (char *p = strtok(buf, " "); p; p = strtok(NULL, " ")) {
        if (nt == 8)
            return 0;
        tok[nt++] = p;
    }
    if (nt < 3 || strcmp(tok[0], "DMM1") != 0 ||
        strncmp(tok[1], "seq=", 4) != 0)
        return 0;
    for (const char *p = tok[1] + 4; *p; p++)
        if (*p < '0' || *p > '9')
            return 0;
    if (strcmp(tok[2], "ok=0") == 0)
        return nt == 4 && strncmp(tok[3], "why=", 4) == 0 &&
               in_list(tok[3] + 4, strlen(tok[3] + 4), WHY);
    if (strcmp(tok[2], "ok=1") != 0 || nt != 8)
        return 0;
    if (strncmp(tok[3], "meter=", 6) || strlen(tok[3]) == 6)
        return 0;
    if (strncmp(tok[4], "fn=", 3) || !in_list(tok[4] + 3, strlen(tok[4] + 3), FNS))
        return 0;
    if (strncmp(tok[5], "val=", 4))
        return 0;
    const char *v = tok[5] + 4;
    if (strcmp(v, "OL") != 0 && !is_decimal(v, strlen(v)))
        return 0;
    if (strncmp(tok[6], "unit=", 5) ||
        !in_list(tok[6] + 5, strlen(tok[6] + 5), UNITS))
        return 0;
    if (strncmp(tok[7], "flags=", 6))
        return 0;
    const char *f = tok[7] + 6;
    if (strcmp(f, "-") == 0)
        return 1;
    while (*f) {
        const char *e = strchr(f, ',');
        size_t l = e ? (size_t)(e - f) : strlen(f);
        if (!in_list(f, l, FLAGS))
            return 0;
        f += l;
        if (*f == ',') {
            f++;
            if (!*f)
                return 0;
        }
    }
    return 1;
}

/* ---- Vectors: frame -> expected line ------------------------------------- */

typedef struct {
    const char *name;
    dmm_family_t fam;
    const char *hex;
    int rc;
    const char *line; /* with seq=1 meter=T, NULL if rc != OK or no line */
} vec_t;

static const vec_t VECS[] = {
    /* OWON plus */
    {"OWON_VDC", DMM_FAM_UNKNOWN, "23 00 04 00 39 30", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=VDC val=12.345 unit=V flags=AUTO\n"},
    {"OWON_VAC_NEG_MV", DMM_FAM_UNKNOWN, "59 00 00 00 D2 84", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=VAC val=-123.4 unit=mV flags=-\n"},
    {"OWON_OHM_OL", DMM_FAM_UNKNOWN, "2F 01 03 00 00 00", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=OHM val=OL unit=kohm flags=HOLD,REL\n"},
    {"OWON_CAP_NF", DMM_FAM_UNKNOWN, "4A 01 38 00 D6 01", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=CAP val=4.70 unit=nF flags=MIN,MAX,LOWBAT\n"},
    {"OWON_CAP_PF", DMM_FAM_UNKNOWN, "41 01 00 00 D2 04", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=CAP val=0.1234 unit=nF flags=-\n"},
    {"OWON_TEMPC_NEG", DMM_FAM_UNKNOWN, "21 02 00 00 FA 80", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=TEMPC val=-25.0 unit=C flags=-\n"},
    {"OWON_HZ_KHZ", DMM_FAM_UNKNOWN, "AB 01 04 00 E8 03", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=HZ val=1.000 unit=kHz flags=AUTO\n"},
    {"OWON_DIODE", DMM_FAM_UNKNOWN, "A3 02 00 00 32 02", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=DIODE val=0.562 unit=V flags=-\n"},
    {"OWON_HFE", DMM_FAM_UNKNOWN, "20 03 00 00 64 00", DMM_OK, NULL},
    {"OWON_FN14", DMM_FAM_UNKNOWN, "A0 03 00 00 00 00", DMM_E_FIELD, NULL},
    /* old OWON B35 */
    {"OLD_VDC", DMM_FAM_UNKNOWN, "2B 30 35 30 30 20 31 30 00 00 80 00 0D 0A",
     DMM_OK, "DMM1 seq=1 ok=1 meter=T fn=VDC val=0.500 unit=V flags=AUTO\n"},
    {"OLD_VAC_MV", DMM_FAM_UNKNOWN, "2D 31 32 33 34 20 34 08 00 40 80 00 0D 0A",
     DMM_OK, "DMM1 seq=1 ok=1 meter=T fn=VAC val=-123.4 unit=mV flags=-\n"},
    {"OLD_KOHM_OL", DMM_FAM_UNKNOWN, "2B 3F 30 30 3F 20 30 20 00 20 20 00 0D 0A",
     DMM_OK, "DMM1 seq=1 ok=1 meter=T fn=OHM val=OL unit=kohm flags=AUTO\n"},
    {"OLD_NO_CRLF", DMM_FAM_UNKNOWN, "2B 30 35 30 30 20 31 30 00 00 80 00 0D 0D",
     DMM_E_HEADER, NULL},
    {"OLD_BAD_DIGIT", DMM_FAM_UNKNOWN, "2B 30 35 3A 30 20 31 30 00 00 80 00 0D 0A",
     DMM_E_FIELD, NULL},
    {"OLD_TWO_UNITS", DMM_FAM_UNKNOWN, "2B 30 35 30 30 20 31 30 00 00 C0 00 0D 0A",
     DMM_E_FIELD, NULL},
    /* BDM */
    {"BDM_VDC", DMM_FAM_UNKNOWN, "1B 84 70 55 18 4C 7D 7F 66 FA 3A", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=VDC val=1.234 unit=V flags=AUTO\n"},
    {"BDM_VAC_MV_NEG", DMM_FAM_UNKNOWN, "1B 84 70 45 A2 6B EF 76 6E 9A 3B", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=VAC val=-12.5 unit=mV flags=-\n"},
    {"BDM_KOHM_OL", DMM_FAM_UNKNOWN, "1B 84 70 55 42 AA 33 71 66 AC 3A", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=OHM val=OL unit=kohm flags=AUTO\n"},
    {"BDM_CAP_UF", DMM_FAM_UNKNOWN, "1B 84 70 55 E2 5F D8 6A 36 AA 3B", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=CAP val=4.70 unit=uF flags=HOLD\n"},
    {"BDM_BAD_GLYPH", DMM_FAM_UNKNOWN, "1B 84 70 55 18 CC 73 7F 66 FA 3B",
     DMM_E_FIELD, NULL},
    {"BDM_TWO_BASES", DMM_FAM_UNKNOWN, "1B 84 70 55 18 4C 7D 7F 66 3A 3B",
     DMM_E_FIELD, NULL},
    {"BDM_TYPE2", DMM_FAM_UNKNOWN, "1B 84 71 55 18 4C 7D 7F 66 FA 3B",
     DMM_E_UNSUPPORTED, NULL},
    {"BDM_BAD_HEADER", DMM_FAM_UNKNOWN, "1B 85 70 55 18 4C 7D 7F 66 FA 3A",
     DMM_E_HEADER, NULL},
    /* UNI-T */
    {"UNIT_VDC", DMM_FAM_UNIT,
     "AB CD 10 02 31 20 20 31 2E 32 33 34 00 00 00 00 00 02 F3", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=VDC val=1.234 unit=V flags=AUTO\n"},
    {"UNIT_MOHM_OL", DMM_FAM_UNIT,
     "AB CD 10 06 34 20 20 20 4F 2E 4C 20 00 00 00 00 00 03 0B", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=OHM val=OL unit=Mohm flags=AUTO\n"},
    {"UNIT_CAP_UF", DMM_FAM_UNIT,
     "AB CD 10 09 32 20 20 34 37 2E 30 20 00 00 03 04 00 02 F3", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=CAP val=47.0 unit=uF flags=HOLD,REL\n"},
    {"UNIT_DCMV_NEG", DMM_FAM_UNIT,
     "AB CD 10 03 30 20 2D 31 32 2E 33 34 00 00 00 02 00 03 02", DMM_OK,
     "DMM1 seq=1 ok=1 meter=T fn=VDC val=-12.34 unit=mV flags=AUTO,LOWBAT\n"},
    {"UNIT_BAD_SUM", DMM_FAM_UNIT,
     "AB CD 10 02 31 20 20 31 2E 32 33 34 00 00 00 00 00 02 F2",
     DMM_E_CHECKSUM, NULL},
    {"UNIT_FN31", DMM_FAM_UNIT,
     "AB CD 10 1F 30 20 20 31 2E 32 33 34 00 00 00 00 00 03 0F", DMM_E_FIELD,
     NULL},
    {"UNIT_RANGE8", DMM_FAM_UNIT,
     "AB CD 10 02 38 20 20 31 2E 32 33 34 00 00 00 00 00 02 FA", DMM_E_FIELD,
     NULL},
    {"UNIT_TWO_DOTS", DMM_FAM_UNIT,
     "AB CD 10 02 31 20 20 31 2E 32 2E 33 00 00 00 00 00 02 ED", DMM_E_FIELD,
     NULL},
    {"UNIT_NCV", DMM_FAM_UNIT,
     "AB CD 10 14 30 20 20 20 20 20 20 33 00 00 00 00 00 02 BF", DMM_OK, NULL},
    {"UNIT_NAME_AS_DATA", DMM_FAM_UNIT, "AB CD 08 55 54 36 30 42 54 03 25",
     DMM_E_LEN, NULL},
};

static void test_vectors(void)
{
    for (size_t i = 0; i < sizeof(VECS) / sizeof(VECS[0]); i++) {
        const vec_t *v = &VECS[i];
        uint8_t f[64];
        size_t n = unhex(v->hex, f, sizeof f);
        dmm_reading_t r;
        int rc = dmm_decode(v->fam, f, n, &r, NULL);
        if (rc != v->rc) {
            g_fail++;
            printf("FAIL %s: rc %d, want %d\n", v->name, rc, v->rc);
            continue;
        }
        g_pass++;
        char line[DMM_LINE_MAX + 1];
        size_t ln = rc == DMM_OK ? dmm_format_ok(1, "T", &r, line, sizeof line) : 0;
        if (v->line) {
            CHECK(ln == strlen(v->line));
            CHECK_STR(line, v->line);
            CHECK(valid_line(line));
            printf("  %-17s -> %s", v->name, line);
        } else {
            /* decodes (or not) but has no DMM1 unit: no ok=1 line */
            CHECK(ln == 0);
            printf("  %-17s -> rc %d, no ok=1 line\n", v->name, rc);
        }
    }
}

/* Every shorter or longer frame is rejected, every bit flip is survived. */
static void test_truncation_and_flips(void)
{
    for (size_t i = 0; i < sizeof(VECS) / sizeof(VECS[0]); i++) {
        const vec_t *v = &VECS[i];
        if (v->rc != DMM_OK)
            continue;
        uint8_t f[64];
        size_t n = unhex(v->hex, f, sizeof f);
        dmm_family_t fam = v->fam;
        dmm_decode(fam, f, n, &(dmm_reading_t){0}, &fam);
        dmm_reading_t r;
        for (size_t k = 0; k < n; k++)
            CHECK(dmm_decode(fam, f, k, &r, NULL) == DMM_E_LEN);
        uint8_t g[65];
        memcpy(g, f, n);
        g[n] = 0;
        CHECK(dmm_decode(fam, g, n + 1, &r, NULL) == DMM_E_LEN);
        for (size_t bit = 0; bit < n * 8; bit++) {
            memcpy(g, f, n);
            g[bit / 8] ^= (uint8_t)(1u << (bit % 8));
            int rc = dmm_decode(fam, g, n, &r, NULL);
            char line[DMM_LINE_MAX + 1];
            if (rc == DMM_OK && dmm_format_ok(7, "x", &r, line, sizeof line))
                CHECK(valid_line(line));
            /* checksummed UNI-T frames: every single flip is caught */
            if (fam == DMM_FAM_UNIT)
                CHECK(rc != DMM_OK);
        }
    }
    dmm_reading_t r;
    CHECK(dmm_decode(DMM_FAM_UNKNOWN, NULL, 6, &r, NULL) == DMM_E_ARG);
    CHECK(dmm_decode(DMM_FAM_UNKNOWN, (const uint8_t *)"", 0, &r, NULL) ==
          DMM_E_LEN);
    CHECK(dmm_decode_owon_plus((const uint8_t *)"abcdef", 6, NULL) == DMM_E_ARG);
}

/* Random input everywhere: must not crash; any ok line must be valid. */
static uint32_t rng_state = 12345u;
static uint32_t rnd(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void test_fuzz(void)
{
    static const dmm_family_t FAMS[] = {DMM_FAM_UNKNOWN, DMM_FAM_OWON_PLUS,
                                        DMM_FAM_OWON_OLD, DMM_FAM_BDM,
                                        DMM_FAM_UNIT};
    int oks = 0, bad_lines = 0;
    for (int it = 0; it < 200000; it++) {
        uint8_t f[24];
        size_t n = rnd() % sizeof f;
        for (size_t i = 0; i < n; i++)
            f[i] = (uint8_t)rnd();
        /* make headers likely so the deeper code is reached */
        if (it % 4 == 1 && n >= 2) { f[0] = 0x1B; f[1] = 0x84; }
        if (it % 4 == 2 && n >= 3) { f[0] = 0xAB; f[1] = 0xCD; f[2] = 0x10; }
        dmm_reading_t r;
        int rc = dmm_decode(FAMS[it % 5], f, n, &r, NULL);
        if (rc == DMM_OK) {
            char line[DMM_LINE_MAX + 1];
            if (dmm_format_ok(rnd(), "fz", &r, line, sizeof line)) {
                oks++;
                if (!valid_line(line)) {
                    bad_lines++;
                    printf("bad line: %s", line);
                }
            }
        }
    }
    CHECK(bad_lines == 0);
    CHECK(oks > 0);
    printf("  fuzz: 200000 random frames, %d gave ok lines, %d invalid\n", oks,
           bad_lines);
}

/* ---- Formatter ------------------------------------------------------------- */

static void test_format(void)
{
    char line[DMM_LINE_MAX + 1];
    dmm_reading_t r = {0};

    /* worst case still fits: long name, max digits, all flags */
    r.fn = DMM_FN_TEMPF;
    r.base = DMM_BASE_OHM;
    r.exp10 = 0;
    r.mant = -2147483647;
    r.decimals = 12;
    r.flags = 0x3F;
    size_t n = dmm_format_ok(4294967295u, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", &r, line,
                             sizeof line);
    CHECK(n > 0 && n <= DMM_LINE_MAX);
    CHECK(valid_line(line));
    CHECK(strstr(line, "meter=ABCDEFGHIJKL ") != NULL);
    CHECK(strstr(line, "val=-0.002147483647 ") != NULL);
    CHECK(strstr(line, "flags=AUTO,HOLD,REL,MIN,MAX,LOWBAT\n") != NULL);
    printf("  worst case (%zu bytes): %s", n, line);

    /* every function, base, prefix, size: 0 or a valid line */
    int lines = 0;
    static const int32_t MANTS[] = {0, 1, -1, 9, 12345, -99999, 2147483647,
                                    -2147483647 - 1};
    for (int fn = 0; fn < DMM_FN_COUNT + 1; fn++)
        for (int b = 0; b <= DMM_BASE_DEGF + 1; b++)
            for (int e = -12; e <= 9; e += 3)
                for (size_t m = 0; m < sizeof MANTS / sizeof MANTS[0]; m++)
                    for (int d = 0; d <= 14; d++)
                        for (int ol = 0; ol < 2; ol++) {
                            dmm_reading_t q = {0};
                            q.fn = (dmm_fn_t)fn;
                            q.base = (dmm_base_t)b;
                            q.exp10 = (int8_t)e;
                            q.mant = MANTS[m];
                            q.decimals = (uint8_t)d;
                            q.overload = (uint8_t)ol;
                            q.flags = (uint8_t)(m * 7);
                            size_t k = dmm_format_ok(1, "m", &q, line, sizeof line);
                            if (k) {
                                lines++;
                                if (!valid_line(line)) {
                                    CHECK(!"invalid line");
                                    printf("  %s", line);
                                }
                            } else {
                                CHECK(line[0] == 0);
                            }
                        }
    CHECK(lines > 1000);

    /* the line is too long for a small buffer: refused, not cut */
    r = (dmm_reading_t){DMM_FN_VDC, DMM_BASE_V, 0, 0, 1234, 3, 0};
    CHECK(dmm_format_ok(1, "x", &r, line, 20) == 0 && line[0] == 0);
    CHECK(dmm_format_ok(1, "x", &r, NULL, 0) == 0);

    /* rescaling keeps the value */
    r = (dmm_reading_t){DMM_FN_OHM, DMM_BASE_OHM, 9, 0, 1234, 3, 0}; /* 1.234 G */
    dmm_format_ok(1, "x", &r, line, sizeof line);
    CHECK(strstr(line, "val=1234 unit=Mohm") != NULL);
    r = (dmm_reading_t){DMM_FN_VDC, DMM_BASE_V, 3, 0, 1050, 3, 0}; /* 1.050 kV */
    dmm_format_ok(1, "x", &r, line, sizeof line);
    CHECK(strstr(line, "val=1050 unit=V") != NULL);
    r = (dmm_reading_t){DMM_FN_VDC, DMM_BASE_V, -6, 0, 5, 1, 0}; /* 0.5 uV */
    dmm_format_ok(1, "x", &r, line, sizeof line);
    CHECK(strstr(line, "val=0.0005 unit=mV") != NULL);
    r = (dmm_reading_t){DMM_FN_CAP, DMM_BASE_FARAD, 0, 0, 2, 0, 0}; /* 2 F */
    dmm_format_ok(1, "x", &r, line, sizeof line);
    CHECK(strstr(line, "val=2000 unit=mF") != NULL);
    r = (dmm_reading_t){DMM_FN_VDC, DMM_BASE_V, 6, 0, 2147483647, 0, 0};
    CHECK(dmm_format_ok(1, "x", &r, line, sizeof line) == 0); /* overflow */
    r = (dmm_reading_t){DMM_FN_NCV, DMM_BASE_NONE, 0, 0, 3, 0, 0};
    CHECK(dmm_format_ok(1, "x", &r, line, sizeof line) == 0);

    /* names are sanitised */
    r = (dmm_reading_t){DMM_FN_VDC, DMM_BASE_V, 0, 0, 1, 0, 0};
    dmm_format_ok(1, "OW 18E\n=x", &r, line, sizeof line);
    CHECK(strstr(line, "meter=OW_18E__x ") != NULL);
    dmm_format_ok(1, "", &r, line, sizeof line);
    CHECK(strstr(line, "meter=meter ") != NULL);

    CHECK(dmm_format_fail(0, DMM_WHY_NO_METER, line, sizeof line) > 0);
    CHECK_STR(line, "DMM1 seq=0 ok=0 why=no-meter\n");
    dmm_format_fail(4294967295u, DMM_WHY_STALE, line, sizeof line);
    CHECK_STR(line, "DMM1 seq=4294967295 ok=0 why=stale\n");
    dmm_format_fail(3, DMM_WHY_ERROR, line, sizeof line);
    CHECK_STR(line, "DMM1 seq=3 ok=0 why=error\n");
}

/* ---- UNI-T framing and handshake ----------------------------------------- */

static void test_unit_cmd(void)
{
    uint8_t b[6];
    /* literal command bytes from libreble/multimeter docs/protocols/uni-t.md */
    static const uint8_t NAME[6] = {0xAB, 0xCD, 0x03, 0x5F, 0x01, 0xDA};
    static const uint8_t DATA[6] = {0xAB, 0xCD, 0x03, 0x5D, 0x01, 0xD8};
    CHECK(dmm_unit_cmd(DMM_UNIT_CMD_GET_NAME, b) == 6 && !memcmp(b, NAME, 6));
    CHECK(dmm_unit_cmd(DMM_UNIT_CMD_GET_DATA, b) == 6 && !memcmp(b, DATA, 6));
}

typedef struct {
    int data, other;
    size_t lens[16];
    int n;
} frames_seen_t;

static void on_frame(void *ctx, dmm_unit_kind_t kind, const uint8_t *f,
                     size_t n)
{
    frames_seen_t *s = ctx;
    if (kind == DMM_UNIT_DATA) {
        dmm_reading_t r;
        CHECK(dmm_decode_unit(f, n, &r) == DMM_OK);
        s->data++;
    } else {
        s->other++;
    }
    if (s->n < 16)
        s->lens[s->n++] = n;
}

static void test_unit_stream(void)
{
    uint8_t name[16], data[24], bad[24], stream[256];
    size_t nn = unhex("AB CD 08 55 54 36 30 42 54 03 25", name, sizeof name);
    size_t nd = unhex("AB CD 10 02 31 20 20 31 2E 32 33 34 00 00 00 00 00 02 F3",
                      data, sizeof data);
    size_t nb = unhex("AB CD 10 02 31 20 20 31 2E 32 33 34 00 00 00 00 00 02 F2",
                      bad, sizeof bad);
    /* garbage, a false header with a huge length, name, bad frame, data x2 */
    size_t n = 0;
    static const uint8_t junk[] = {0x00, 0xAB, 0xAB, 0xCD, 0xFF, 0x12, 0xCD};
    memcpy(stream + n, junk, sizeof junk);
    n += sizeof junk;
    memcpy(stream + n, name, nn);
    n += nn;
    memcpy(stream + n, bad, nb);
    n += nb;
    memcpy(stream + n, data, nd);
    n += nd;
    /* a frame cut short (lost bytes): the next good frame starts inside the
     * span its length claims, so resync must not skip that span */
    memcpy(stream + n, data, 5);
    n += 5;
    memcpy(stream + n, data, nd);
    n += nd;

    for (size_t chunk = 1; chunk <= n; chunk++) {
        dmm_unit_rx_t rx;
        frames_seen_t s = {0};
        dmm_unit_rx_init(&rx);
        for (size_t i = 0; i < n; i += chunk) {
            size_t k = (n - i < chunk) ? n - i : chunk;
            dmm_unit_rx_feed(&rx, stream + i, k, on_frame, &s);
        }
        if (s.other != 1 || s.data != 2) {
            g_fail++;
            printf("FAIL chunk %zu: other %d data %d\n", chunk, s.other, s.data);
        } else {
            g_pass++;
        }
    }

    /* a stream of pure noise never yields a frame that fails to decode */
    dmm_unit_rx_t rx;
    frames_seen_t s = {0};
    dmm_unit_rx_init(&rx);
    for (int i = 0; i < 100000; i++) {
        uint8_t b = (uint8_t)rnd();
        if (i % 97 == 0) b = 0xAB;
        if (i % 97 == 1) b = 0xCD;
        dmm_unit_rx_feed(&rx, &b, 1, on_frame, &s);
        CHECK(rx.len <= DMM_UNIT_RX_CAP);
    }
    dmm_unit_rx_feed(&rx, NULL, 0, on_frame, &s);
    dmm_unit_rx_feed(NULL, name, nn, on_frame, &s);
}

static void test_unit_handshake(void)
{
    for (int wrap = 0; wrap < 2; wrap++) {
        uint32_t t0 = wrap ? 0xFFFFF000u : 1000u;
        dmm_unit_hs_t hs;
        dmm_unit_hs_init(&hs);
        CHECK(dmm_unit_hs_tick(&hs, t0) == DMM_HS_ACT_NONE);
        CHECK(dmm_unit_hs_frame(&hs, DMM_UNIT_DATA, t0) == DMM_HS_ACT_NONE);
        CHECK(hs.state == DMM_HS_IDLE);

        /* name never answers: 3 sends, then give up */
        CHECK(dmm_unit_hs_start(&hs, t0) == DMM_HS_ACT_SEND_NAME);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 1499) == DMM_HS_ACT_NONE);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 1500) == DMM_HS_ACT_SEND_NAME);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 3000) == DMM_HS_ACT_SEND_NAME);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 4499) == DMM_HS_ACT_NONE);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 4500) == DMM_HS_ACT_GIVE_UP);
        CHECK(hs.state == DMM_HS_FAILED);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 9000) == DMM_HS_ACT_NONE);

        /* name answers, data never comes: 5 GET-DATA, then give up */
        CHECK(dmm_unit_hs_start(&hs, t0) == DMM_HS_ACT_SEND_NAME);
        CHECK(dmm_unit_hs_frame(&hs, DMM_UNIT_OTHER, t0 + 200) ==
              DMM_HS_ACT_SEND_DATA);
        int sends = 1;
        uint32_t t = t0 + 200;
        dmm_hs_action_t a;
        for (;;) {
            t += 700;
            a = dmm_unit_hs_tick(&hs, t);
            if (a != DMM_HS_ACT_SEND_DATA)
                break;
            sends++;
        }
        CHECK(sends == (int)DMM_HS_DATA_TRIES);
        CHECK(a == DMM_HS_ACT_GIVE_UP);

        /* normal: name, data, streaming; silence -> ask again */
        dmm_unit_hs_start(&hs, t0);
        dmm_unit_hs_frame(&hs, DMM_UNIT_OTHER, t0 + 100);
        CHECK(dmm_unit_hs_frame(&hs, DMM_UNIT_DATA, t0 + 300) == DMM_HS_ACT_NONE);
        CHECK(hs.state == DMM_HS_STREAMING);
        CHECK(dmm_unit_hs_frame(&hs, DMM_UNIT_OTHER, t0 + 400) == DMM_HS_ACT_NONE);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 3299) == DMM_HS_ACT_NONE);
        CHECK(dmm_unit_hs_tick(&hs, t0 + 3300) == DMM_HS_ACT_SEND_DATA);
        CHECK(hs.state == DMM_HS_WAIT_DATA);
        /* data before the name reply is fine too */
        dmm_unit_hs_start(&hs, t0);
        CHECK(dmm_unit_hs_frame(&hs, DMM_UNIT_DATA, t0 + 10) == DMM_HS_ACT_NONE);
        CHECK(hs.state == DMM_HS_STREAMING);
    }
    CHECK(dmm_unit_hs_tick(NULL, 0) == DMM_HS_ACT_NONE);
}

/* ---- Hub and connection ---------------------------------------------------- */

static void hub_line(const dmm_hub_t *h, uint32_t now, char *line)
{
    size_t n = dmm_hub_line(h, now, line, DMM_LINE_MAX + 1);
    CHECK(n > 0 && valid_line(line));
}

static void test_hub(void)
{
    for (int wrap = 0; wrap < 2; wrap++) {
        uint32_t t0 = wrap ? 0xFFFFFF00u : 5000u;
        dmm_hub_t h;
        char line[DMM_LINE_MAX + 1];
        uint8_t f[6] = {0x23, 0x00, 0x04, 0x00, 0x39, 0x30};
        uint8_t junk[6] = {0xA0, 0x03, 0, 0, 0, 0};

        dmm_hub_init(&h);
        hub_line(&h, t0, line);
        CHECK_STR(line, "DMM1 seq=0 ok=0 why=no-meter\n");
        /* frames without a connection still count for the PC stand-in, but
         * the line says no-meter until connected */
        dmm_hub_connected(&h, "OW18E", t0);
        hub_line(&h, t0 + 10, line);
        CHECK_STR(line, "DMM1 seq=0 ok=0 why=stale\n");
        CHECK(dmm_hub_frame(&h, DMM_FAM_UNKNOWN, f, 6, t0 + 100) == DMM_OK);
        hub_line(&h, t0 + 100, line);
        CHECK_STR(line, "DMM1 seq=1 ok=1 meter=OW18E fn=VDC val=12.345 unit=V flags=AUTO\n");
        hub_line(&h, t0 + 100 + 2999, line);
        CHECK(strstr(line, "ok=1") != NULL);
        hub_line(&h, t0 + 100 + 3000, line);
        CHECK_STR(line, "DMM1 seq=1 ok=0 why=stale\n");
        CHECK(dmm_hub_frame(&h, DMM_FAM_UNKNOWN, junk, 6, t0 + 4000) == DMM_E_FIELD);
        hub_line(&h, t0 + 4000, line);
        CHECK_STR(line, "DMM1 seq=1 ok=0 why=error\n");
        dmm_hub_frame(&h, DMM_FAM_UNKNOWN, f, 6, t0 + 4500);
        hub_line(&h, t0 + 4500, line);
        CHECK(strstr(line, "seq=2 ok=1") != NULL);
        /* a reading with no DMM1 unit reads as error, seq still counts */
        uint8_t hfe[6] = {0x20, 0x03, 0, 0, 0x64, 0};
        dmm_hub_frame(&h, DMM_FAM_UNKNOWN, hfe, 6, t0 + 5000);
        hub_line(&h, t0 + 5000, line);
        CHECK_STR(line, "DMM1 seq=3 ok=0 why=error\n");
        dmm_hub_disconnected(&h);
        hub_line(&h, t0 + 5001, line);
        CHECK_STR(line, "DMM1 seq=3 ok=0 why=no-meter\n");
        dmm_hub_connected(&h, NULL, t0 + 6000);
        dmm_hub_frame(&h, DMM_FAM_UNKNOWN, f, 6, t0 + 6100);
        hub_line(&h, t0 + 6100, line);
        CHECK(strstr(line, "seq=4 ok=1 meter=meter ") != NULL);
    }
    char line[DMM_LINE_MAX + 1];
    CHECK(dmm_hub_line(NULL, 0, line, sizeof line) > 0);
    CHECK_STR(line, "DMM1 seq=0 ok=0 why=no-meter\n");
    CHECK(dmm_hub_line(NULL, 0, line, 5) == 0);
    CHECK(dmm_hub_sizeof() == sizeof(dmm_hub_t));
}

static size_t feed_str(dmm_conn_t *c, const dmm_hub_t *h, const char *s,
                       char *out, size_t cap, size_t *used)
{
    return dmm_conn_feed(c, h, 0, (const uint8_t *)s, strlen(s), out, cap, used);
}

static int count_lines(const char *out, size_t n)
{
    int k = 0;
    for (size_t i = 0; i < n; i++)
        if (out[i] == '\n')
            k++;
    return k;
}

static void test_conn(void)
{
    dmm_hub_t h;
    dmm_conn_t c;
    char out[1024];
    size_t used, n;
    dmm_hub_init(&h);
    dmm_conn_init(&c);

    n = feed_str(&c, &h, "R\n", out, sizeof out, &used);
    CHECK(used == 2 && count_lines(out, n) == 1);
    CHECK(n == strlen("DMM1 seq=0 ok=0 why=no-meter\n") &&
          !memcmp(out, "DMM1 seq=0 ok=0 why=no-meter\n", n));
    n = feed_str(&c, &h, "R\r\nR\n", out, sizeof out, &used);
    CHECK(used == 5 && count_lines(out, n) == 2);
    n = feed_str(&c, &h, "R", out, sizeof out, &used);
    CHECK(n == 0 && used == 1);
    n = feed_str(&c, &h, "\n", out, sizeof out, &used);
    CHECK(count_lines(out, n) == 1);
    n = feed_str(&c, &h, "X\nRR\nr\n\n \nR \n", out, sizeof out, &used);
    CHECK(n == 0);
    /* overlong line is dropped whole, including an R inside it */
    char big[200];
    memset(big, 'R', sizeof big);
    big[sizeof big - 1] = 0;
    n = feed_str(&c, &h, big, out, sizeof out, &used);
    CHECK(n == 0);
    n = feed_str(&c, &h, "\nR\n", out, sizeof out, &used);
    CHECK(count_lines(out, n) == 1);
    /* output space runs out: stop and resume */
    n = feed_str(&c, &h, "R\nR\nR\n", out, DMM_LINE_MAX + 1, &used);
    CHECK(count_lines(out, n) == 1 && used == 3);
    n = dmm_conn_feed(&c, &h, 0, (const uint8_t *)"R\nR\nR\n" + used, 6 - used,
                      out, sizeof out, &used);
    CHECK(count_lines(out, n) == 2 && used == 3);
    n = feed_str(&c, &h, "R\n", NULL, 0, &used);
    CHECK(n == 0 && used == 1);
    n = feed_str(&c, &h, "\n", out, sizeof out, &used); /* the held '\n' */
    CHECK(count_lines(out, n) == 1);
    CHECK(dmm_conn_feed(NULL, &h, 0, (const uint8_t *)"R\n", 2, out, 10, &used) == 0);
    /* random bytes: never more output than requests, never overflow */
    for (int it = 0; it < 20000; it++) {
        uint8_t b[64];
        size_t k = rnd() % sizeof b;
        int reqs = 0;
        for (size_t i = 0; i < k; i++) {
            uint32_t x = rnd() % 4;
            b[i] = x == 0 ? 'R' : x == 1 ? '\n' : (uint8_t)rnd();
        }
        for (size_t i = 0; i < k; i++)
            if (b[i] == '\n')
                reqs++;
        n = dmm_conn_feed(&c, &h, 0, b, k, out, sizeof out, &used);
        CHECK(n <= sizeof out && count_lines(out, n) <= reqs);
    }
    CHECK(dmm_conn_sizeof() == sizeof(dmm_conn_t));
}

int main(void)
{
    printf("dmm_core host tests\n");
    test_vectors();
    test_truncation_and_flips();
    test_fuzz();
    test_format();
    test_unit_cmd();
    test_unit_stream();
    test_unit_handshake();
    test_hub();
    test_conn();
    printf("%d checks passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
