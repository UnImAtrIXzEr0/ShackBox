/* The DMM bridge's line and DMM.TXT: see dmm_line.h */
#include "dmm_line.h"
#include "home_cfg.h"
#include "lib.h"

static const char *const fn_names[DMM_FN_N] = {
    "VDC", "VAC", "ADC", "AAC", "OHM", "CAP", "HZ", "DUTY", "TEMPC", "TEMPF", "DIODE", "CONT", "NCV", "OTHER",
};

/* each unit: its name, its family, the power of ten of it in the family's base */
static const struct { const char *name; uint8_t fam; int8_t exp; } units[DMM_U_N] = {
    { "V", DMM_FAM_V, 0 },       { "mV", DMM_FAM_V, -3 },     { "A", DMM_FAM_A, 0 },
    { "mA", DMM_FAM_A, -3 },     { "uA", DMM_FAM_A, -6 },     { "ohm", DMM_FAM_OHM, 0 },
    { "kohm", DMM_FAM_OHM, 3 },  { "Mohm", DMM_FAM_OHM, 6 },  { "nF", DMM_FAM_CAP, -3 },
    { "uF", DMM_FAM_CAP, 0 },    { "mF", DMM_FAM_CAP, 3 },    { "Hz", DMM_FAM_HZ, 0 },
    { "kHz", DMM_FAM_HZ, 3 },    { "MHz", DMM_FAM_HZ, 6 },    { "%", DMM_FAM_PCT, 0 },
    { "C", DMM_FAM_C, 0 },       { "F", DMM_FAM_F, 0 },
};

static const char *const fam_units[DMM_FAM_N] = { "", "V", "A", "ohm", "uF", "Hz", "%", "C", "F" };
static const char *const flag_names[DMM_FL_N] = { "AUTO", "HOLD", "REL", "MIN", "MAX", "LOWBAT" };
static const char *const why_names[] = { "error", "no-meter", "stale" };

const char *dmm_fn_name(int fn)
{
    return fn >= 0 && fn < DMM_FN_N ? fn_names[fn] : "?";
}

const char *dmm_unit_name(int unit)
{
    return unit >= 0 && unit < DMM_U_N ? units[unit].name : "?";
}

const char *dmm_why_name(int why)
{
    return why >= 0 && why < (int)(sizeof why_names / sizeof why_names[0]) ? why_names[why] : "?";
}

int dmm_family(int unit)
{
    return unit >= 0 && unit < DMM_U_N ? units[unit].fam : DMM_FAM_NONE;
}

const char *dmm_fam_unit(int fam)
{
    return fam >= 0 && fam < DMM_FAM_N ? fam_units[fam] : "";
}

const char *dmm_err_name(int err)
{
    switch (err) {
    case DMM_OK: return "ok";
    case DMM_E_EMPTY: return "nothing came";
    case DMM_E_TRUNC: return "line cut short";
    case DMM_E_LONG: return "line too long";
    case DMM_E_PREFIX: return "not a DMM1 line";
    case DMM_E_BYTE: return "not ASCII";
    case DMM_E_MISSING: return "a field missing";
    case DMM_E_VALUE: return "a field not readable";
    default: return "?";
    }
}

void dmm_flags_text(char *out, int size, int flags, char sep)
{
    char between[2] = { sep, 0 };
    int k = 0;

    if (size <= 0)
        return;
    out[0] = 0;
    for (int i = 0; i < DMM_FL_N; i++)
        if (flags & 1 << i && k < size - 1)
            k += format(out + k, size - k, "%s%s", k ? between : "", flag_names[i]);
}

/* ------------------------------------------------------------ the line */

/* @v (@len bytes) the same as @word */
static int is(const char *v, int len, const char *word)
{
    return (int)strlen(word) == len && !memcmp(v, word, (unsigned)len);
}

static int find(const char *const *names, int n, const char *v, int len)
{
    for (int i = 0; i < n; i++)
        if (is(v, len, names[i]))
            return i;
    return -1;
}

static int parse_u32(const char *v, int len, uint32_t *out)
{
    uint64_t x = 0;

    if (len < 1 || len > 10)
        return -1;
    for (int i = 0; i < len; i++) {
        if (v[i] < '0' || v[i] > '9')
            return -1;
        x = x * 10 + (uint64_t)(v[i] - '0');
    }
    if (x > 0xFFFFFFFFu)
        return -1;
    *out = (uint32_t)x;
    return 0;
}

/* "-12.345" in a unit 10^@exp of the base: nano-units of the base into
 * *@nano; "OL" (signed or not): *@ol. 0, or -1 if not readable or out of
 * range. */
static int parse_value(const char *v, int len, int exp, int64_t *nano, uint8_t *ol)
{
    int neg = 0, digits = 0, seen = 0, dp = -1, e;
    int64_t m = 0;

    *ol = 0;
    if (len && (*v == '-' || *v == '+')) {
        neg = *v == '-';
        v++;
        len--;
    }
    if (is(v, len, "OL")) {
        *ol = 1;
        *nano = 0;
        return 0;
    }
    for (int i = 0; i < len; i++) {
        if (v[i] == '.') {
            if (dp >= 0)
                return -1;
            dp = 0;
            continue;
        }
        if (v[i] < '0' || v[i] > '9')
            return -1;
        seen++;
        if (m || v[i] != '0')
            digits++;
        if (digits > 18)
            return -1;
        m = m * 10 + (v[i] - '0');
        if (dp >= 0)
            dp++;
    }
    if (!seen)
        return -1;                      /* "", "-", "." */
    if (dp < 0)
        dp = 0;
    for (e = exp + 9 - dp; e > 0; e--) {
        if (m > INT64_MAX / 10)
            return -1;
        m *= 10;
    }
    for (; e < 0; e++)
        m /= 10;                        /* finer than a nano-unit: dropped */
    *nano = neg ? -m : m;
    return 0;
}

static void parse_flags(const char *v, int len, uint8_t *flags)
{
    *flags = 0;
    while (len > 0) {
        int k = 0, i;

        while (k < len && v[k] != ',')
            k++;
        if ((i = find(flag_names, DMM_FL_N, v, k)) >= 0)
            *flags |= (uint8_t)(1 << i);
        v += k + 1;                     /* "-", and names not known: nothing */
        len -= k + 1;
    }
}

int dmm_parse(const char *s, int n, struct dmm_reading *r)
{
    const char *val = 0;
    int len = 0, val_len = 0, have_seq = 0, have_ok = 0, have_fn = 0, have_unit = 0, i;

    if (!s || n <= 0)
        return DMM_E_EMPTY;
    while (len < n && s[len] != '\n')
        len++;
    if (len == n)
        return n > DMM_LINE_MAX ? DMM_E_LONG : DMM_E_TRUNC;
    if (len && s[len - 1] == '\r')
        len--;
    if (len > DMM_LINE_MAX)
        return DMM_E_LONG;
    for (i = 0; i < len; i++)
        if (s[i] < 0x20 || s[i] > 0x7E)
            return DMM_E_BYTE;
    if (len < 4 || memcmp(s, "DMM1", 4) || (len > 4 && s[4] != ' '))
        return DMM_E_PREFIX;
    memset(r, 0, sizeof *r);
    r->fn = DMM_FN_OTHER;
    for (i = 4; i < len;) {
        const char *k, *v;
        int k_len = 0, v_len;

        while (i < len && s[i] == ' ')
            i++;
        k = s + i;
        while (i < len && s[i] != ' ')
            i++;
        if (k == s + i)
            break;
        while (k + k_len < s + i && k[k_len] != '=')
            k_len++;
        if (k + k_len == s + i)
            continue;                   /* no '=': not a key, skipped */
        v = k + k_len + 1;
        v_len = (int)(s + i - v);
        if (is(k, k_len, "seq")) {
            if (parse_u32(v, v_len, &r->seq))
                return DMM_E_VALUE;
            have_seq = 1;
        } else if (is(k, k_len, "ok")) {
            if (!is(v, v_len, "0") && !is(v, v_len, "1"))
                return DMM_E_VALUE;
            r->ok = *v == '1';
            have_ok = 1;
        } else if (is(k, k_len, "meter")) {
            int m = v_len > DMM_METER_MAX ? DMM_METER_MAX : v_len;

            memcpy(r->meter, v, (unsigned)m);
            r->meter[m] = 0;
        } else if (is(k, k_len, "fn")) {
            int f = find(fn_names, DMM_FN_N, v, v_len);

            r->fn = (uint8_t)(f >= 0 ? f : DMM_FN_OTHER);
            have_fn = 1;
        } else if (is(k, k_len, "val")) {
            if (!v_len || v_len > DMM_VAL_MAX)
                return DMM_E_VALUE;
            val = v;
            val_len = v_len;
        } else if (is(k, k_len, "unit")) {
            int u = -1;

            for (int j = 0; j < DMM_U_N && u < 0; j++)
                if (is(v, v_len, units[j].name))
                    u = j;
            if (u < 0)
                return DMM_E_VALUE;     /* not comparable: refused */
            r->unit = (uint8_t)u;
            have_unit = 1;
        } else if (is(k, k_len, "flags")) {
            parse_flags(v, v_len, &r->flags);
        } else if (is(k, k_len, "why")) {
            int w = find(why_names, (int)(sizeof why_names / sizeof why_names[0]), v, v_len);

            r->why = (uint8_t)(w >= 0 ? w : DMM_WHY_ERROR);
        }                               /* any other key: a later bridge's, skipped */
    }
    if (!have_seq || !have_ok)
        return DMM_E_MISSING;
    if (!r->ok)
        return DMM_OK;
    if (!have_fn || !val || !have_unit)
        return DMM_E_MISSING;
    if (parse_value(val, val_len, units[r->unit].exp, &r->nano, &r->ol))
        return DMM_E_VALUE;
    memcpy(r->val, val, (unsigned)val_len);
    r->val[val_len] = 0;
    return DMM_OK;
}

/* ------------------------------------------------------------ the figures */

/* @x as decimal into @out: its length */
static int u64_text(char *out, uint64_t x)
{
    char t[24];
    int n = 0, k = 0;

    do {
        t[n++] = (char)('0' + x % 10);
        x /= 10;
    } while (x);
    while (n)
        out[k++] = t[--n];
    out[k] = 0;
    return k;
}

void dmm_show(char *out, int size, int64_t nano, int fam)
{
    static const uint64_t p10[] = { 1, 10, 100, 1000, 1000000, 1000000000 };
    const char *unit = dmm_fam_unit(fam);
    uint64_t a, whole, frac, div;
    int shift = 0, dec;                 /* @shift: the shown unit is 10^shift of the base */
    char t[48];
    int k = 0;

    if (size <= 0)
        return;
    if (nano == DMM_GAP) {
        format(out, size, "--");
        return;
    }
    a = nano < 0 ? (uint64_t)-(nano + 1) + 1 : (uint64_t)nano;
    switch (fam) {
    case DMM_FAM_V:
        if (a < (uint64_t)DMM_NANO)
            shift = -3, unit = "mV";
        break;
    case DMM_FAM_A:
        if (a < (uint64_t)DMM_NANO / 1000)
            shift = -6, unit = "uA";
        else if (a < (uint64_t)DMM_NANO)
            shift = -3, unit = "mA";
        break;
    case DMM_FAM_OHM:
        if (a >= (uint64_t)DMM_NANO * 1000000)
            shift = 6, unit = "Mohm";
        else if (a >= (uint64_t)DMM_NANO * 1000)
            shift = 3, unit = "kohm";
        break;
    case DMM_FAM_CAP:
        if (a < (uint64_t)DMM_NANO)
            shift = -3, unit = "nF";
        else if (a >= (uint64_t)DMM_NANO * 1000)
            shift = 3, unit = "mF";
        break;
    case DMM_FAM_HZ:
        if (a >= (uint64_t)DMM_NANO * 1000000)
            shift = 6, unit = "MHz";
        else if (a >= (uint64_t)DMM_NANO * 1000)
            shift = 3, unit = "kHz";
        break;
    }
    /* a in nano-units of the shown unit */
    if (shift > 0)
        a /= p10[shift == 3 ? 3 : 4];
    else if (shift < 0)
        a *= p10[shift == -3 ? 3 : 4];
    whole = a / (uint64_t)DMM_NANO;
    dec = whole >= 1000 ? 0 : whole >= 100 ? 1 : whole >= 10 ? 2 : 3;
    div = (uint64_t)DMM_NANO / (dec == 0 ? 1 : dec == 1 ? 10 : dec == 2 ? 100 : 1000);
    a = (a + div / 2) / div;            /* rounded to @dec places */
    whole = a / (dec == 0 ? 1 : dec == 1 ? 10 : dec == 2 ? 100 : 1000);
    frac = a % (dec == 0 ? 1 : dec == 1 ? 10 : dec == 2 ? 100 : 1000);
    if (nano < 0 && a)
        t[k++] = '-';
    k += u64_text(t + k, whole);
    if (dec) {
        char f[8];
        int fl = u64_text(f, frac);

        t[k++] = '.';
        for (int i = fl; i < dec; i++)
            t[k++] = '0';
        memcpy(t + k, f, (unsigned)fl);
        k += fl;
    }
    t[k] = 0;
    format(out, size, unit[0] ? "%s %s" : "%s", t, unit);
}

/* ------------------------------------------------------------ DMM.TXT */

void dmm_cfg_default(struct dmm_cfg *c)
{
    format(c->host, sizeof c->host, "%s", DMM_HOST);
    c->ip = home_ip_parse(c->host);
    c->port = DMM_PORT;
}

static int key_is(const char *a, int n, const char *b)
{
    if ((int)strlen(b) != n)
        return 0;
    for (int i = 0; i < n; i++)
        if ((a[i] >= 'a' && a[i] <= 'z' ? a[i] - 32 : a[i]) != b[i])
            return 0;
    return 1;
}

void dmm_cfg_parse(const char *text, struct dmm_cfg *c, int *bad)
{
    *bad = 0;
    while (*text) {
        const char *line = text, *eq, *k, *v;
        int len = 0, k_len, v_len, ok = 0;

        while (line[len] && line[len] != '\n')
            len++;
        text = line + len + (line[len] == '\n');
        while (len && (line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t'))
            len--;
        while (len && (*line == ' ' || *line == '\t'))
            line++, len--;
        if (!len || *line == '#' || *line == ';')
            continue;
        for (eq = line; eq < line + len && *eq != '='; eq++)
            ;
        k = line;
        k_len = (int)(eq - line);
        while (k_len && (k[k_len - 1] == ' ' || k[k_len - 1] == '\t'))
            k_len--;
        v = eq + 1;
        v_len = eq < line + len ? (int)(line + len - v) : -1;
        while (v_len > 0 && (*v == ' ' || *v == '\t'))
            v++, v_len--;
        if (v_len > 0 && key_is(k, k_len, "HOST") && v_len <= DMM_HOST_MAX) {
            ok = 1;
            for (int i = 0; i < v_len; i++)
                if (!((v[i] >= '0' && v[i] <= '9') || (v[i] >= 'a' && v[i] <= 'z') ||
                      (v[i] >= 'A' && v[i] <= 'Z') || v[i] == '.' || v[i] == '-'))
                    ok = 0;
            if (ok) {
                memcpy(c->host, v, (unsigned)v_len);
                c->host[v_len] = 0;
                c->ip = home_ip_parse(c->host);
            }
        } else if (v_len > 0 && key_is(k, k_len, "PORT")) {
            uint32_t p;

            if (!parse_u32(v, v_len, &p) && p >= 1 && p <= 65535) {
                c->port = (uint16_t)p;
                ok = 1;
            }
        }
        if (!ok)
            ++*bad;
    }
}
