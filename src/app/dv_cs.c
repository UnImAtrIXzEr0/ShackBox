/* D-STAR's call signs, checked: see dv_cs.h */
#include "dv_cs.h"

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

static int is_letter(int c)
{
    return c >= 'A' && c <= 'Z';
}

static int is_digit(int c)
{
    return c >= '0' && c <= '9';
}

int dv_cs_char_ok(int c)
{
    return is_letter(c) || is_digit(c) || c == ' ' || c == '/';
}

/* @n characters of @s the same as @t's */
static int same_n(const char *s, const char *t, int n)
{
    for (int i = 0; i < n; i++)
        if (s[i] != t[i])
            return 0;
    return 1;
}

void dv_cs_trim(const char *s, int n, char *out)
{
    int len = 0;

    while (len < n && s[len])
        len++;
    while (len > 0 && s[len - 1] == ' ')
        len--;
    for (int i = 0; i < len; i++)
        out[i] = s[i];
    out[len] = 0;
}

void dv_cs_field(const char *field, int n, char *out)
{
    int len = 0;

    if (field[0] == 0) {
        out[0] = 0;
        return;
    }
    for (; len < n && field[len]; len++)
        out[len] = field[len];
    out[len] = 0;
}

/* @len characters of @in into @out, padded with spaces to @n */
static void pad(const char *in, int len, int n, char *out)
{
    int i = 0;

    for (; i < len && i < n; i++)
        out[i] = in[i];
    for (; i < n; i++)
        out[i] = ' ';
    out[n] = 0;
}

/* a station's call of @n characters at @s: letters and digits, a letter
 * and a digit at least */
static int base_ok(const char *s, int n)
{
    int letters = 0, digits = 0;

    if (n < 3 || n > 7)
        return 0;
    for (int i = 0; i < n; i++) {
        if (is_letter(s[i]))
            letters++;
        else if (is_digit(s[i]))
            digits++;
        else
            return 0;
    }
    return letters && digits;
}

/* @c (8 characters, capitals): a repeater, module in position 8 */
static int rpt_ok(const char *c)
{
    int n = 7;

    while (n > 0 && c[n - 1] == ' ')
        n--;
    return is_letter(c[7]) && base_ok(c, n);
}

/* @in as a repeater into @t (capitals, 8 + NUL): 0, or why not */
static const char *take_rpt(const char *in, int len, char *t)
{
    int sp = -1;

    if (len == DV_CS_LEN) {
        pad(in, len, DV_CS_LEN, t);
    } else {
        for (int i = 0; i < len; i++)
            if (in[i] == ' ') {
                if (sp >= 0)
                    return "A repeater: CALL and module";
                sp = i;
            }
        if (sp < 0 || sp != len - 2)
            return "Module: a space, then A-Z";
        pad(in, sp, 7, t);
        t[7] = in[len - 1];
        t[8] = 0;
    }
    if (!rpt_ok(t))
        return "A repeater: CALL (3-7) + module";
    return 0;
}

static const char *take_my(const char *in, int len)
{
    int letters = 0, digits = 0, prev = '/';

    if (len < 3)
        return "MY: 3-8 letters, digits, /";
    for (int i = 0; i < len; i++) {
        int c = in[i];

        if (is_letter(c))
            letters++;
        else if (is_digit(c))
            digits++;
        else if (c != '/' || prev == '/')
            return "MY: 3-8 letters, digits, /";
        prev = c;
    }
    if (prev == '/' || !letters || !digits)
        return "MY: a call, as N0CALL";
    return 0;
}

const char *dv_cs_take(int f, const char *in, char *out)
{
    char t[DV_CS_LEN + 1];
    int n = f == DV_CS_NOTE ? DV_CS_NOTE_LEN : DV_CS_LEN, len = 0, start = 0;
    const char *why = 0;

    out[0] = 0;
    if (f < 0 || f >= DV_CS_N || !in)
        return "No such field";
    /* the text in capitals, trailing spaces cut */
    for (; in[len]; len++) {
        if (len == n)
            return f == DV_CS_NOTE ? "The note: 4 at most" : "8 characters at most";
        t[len] = (char)up(in[len]);
        if (!dv_cs_char_ok(t[len]))
            return "Only A-Z 0-9 space /";
    }
    while (len > 0 && t[len - 1] == ' ')
        len--;
    t[len] = 0;
    if (f != DV_CS_UR && f != DV_CS_NOTE)
        while (start < len && t[start] == ' ')
            start++;                    /* a call does not start with spaces */
    switch (f) {
    case DV_CS_UR:
        if (!len)
            return "UR: not empty (CQCQCQ)";
        if (len == 1 && (t[0] == 'E' || t[0] == 'I' || t[0] == 'U')) {
            pad("", 0, 7, out);
            out[7] = t[0];
            out[8] = 0;
            return 0;
        }
        if (len == 1)
            return "UR: a call, or E, I, U alone";
        break;
    case DV_CS_R1:
    case DV_CS_R2:
        if (start == len || (len - start == 6 && same_n(t + start, "DIRECT", 6)))
            return 0;                   /* not set: simplex */
        if (start)
            return "A repeater: no space first";
        if ((why = take_rpt(t, len, out)) != 0) {
            out[0] = 0;
            return why;
        }
        if ((out[7] == 'G') != (f == DV_CS_R2)) {
            out[0] = 0;
            return f == DV_CS_R2 ? "R2: the gateway, module G" : "R1: a module, not G";
        }
        return 0;
    case DV_CS_MY:
        if (start == len)
            return 0;
        if (start || (why = take_my(t, len)) != 0)
            return why ? why : "MY: no space first";
        break;
    default:                            /* the note */
        if (!len)
            return 0;
        break;
    }
    pad(t, len, n, out);
    return 0;
}

const char *dv_cs_pair(const char *r1, const char *r2)
{
    if (!r2[0])
        return 0;
    if (!r1[0])
        return "R2 needs R1";
    if (!same_n(r1, r2, 7))
        return "R2: R1's own gateway";
    return 0;
}

int dv_cs_gateway(const char *rpt, char *gw)
{
    char t[DV_CS_LEN + 1];
    int len = 0;

    gw[0] = 0;
    while (len < DV_CS_LEN && rpt[len])
        len++;
    if (len != DV_CS_LEN)
        return -1;
    for (int i = 0; i < DV_CS_LEN; i++)
        t[i] = (char)up(rpt[i]);
    t[DV_CS_LEN] = 0;
    if (!rpt_ok(t))
        return -1;
    pad(t, 7, 7, gw);
    gw[7] = 'G';
    gw[8] = 0;
    return 0;
}

/* a heard repeater field (trailing spaces cut) as 8 characters into @t */
static int heard(const char *s, char *t)
{
    int len = 0;

    if (!s)
        return -1;
    while (s[len] && len <= DV_CS_LEN)
        len++;
    if (len > DV_CS_LEN || len == 0)
        return -1;
    pad(s, len, DV_CS_LEN, t);
    for (int i = 0; i < DV_CS_LEN; i++)
        t[i] = (char)up(t[i]);
    return rpt_ok(t) && t[7] != 'G' ? 0 : -1;
}

int dv_cs_from_heard(const char *rpt1, const char *rpt2, char *r1, char *r2)
{
    r1[0] = r2[0] = 0;
    if (heard(rpt1, r1) && heard(rpt2, r1)) {
        r1[0] = 0;
        return -1;
    }
    return dv_cs_gateway(r1, r2) ? (r1[0] = 0, -1) : 0;
}

int dv_cs_ur_kind(const char *ur)
{
    char t[DV_CS_LEN + 1];
    int blank7 = 1;

    int len = 0;

    if (!ur || !ur[0])
        return DV_UR_NONE;
    while (len < DV_CS_LEN && ur[len])
        len++;
    pad(ur, len, DV_CS_LEN, t);
    for (int i = 0; i < 7; i++)
        if (t[i] != ' ')
            blank7 = 0;
    if (same_n(t, "CQCQCQ  ", 8))
        return DV_UR_CQ;
    if (blank7)
        return t[7] == 'U' ? DV_UR_UNLINK : t[7] == 'E' ? DV_UR_ECHO
               : t[7] == 'I' ? DV_UR_INFO : DV_UR_NONE;
    if (t[0] == '/')
        return DV_UR_ROUTE;
    if (t[7] == 'L' && t[6] != ' ' && is_letter(t[6]))
        return DV_UR_LINK;              /* "REF001CL": REF001 module C, linked */
    return DV_UR_CALL;
}

const char *dv_cs_ur_kind_name(int kind)
{
    static const char *const names[] = {
        "", "CQ", "Call", "Repeater", "Link", "Unlink", "Echo", "Info",
    };

    return kind >= 0 && kind < (int)(sizeof names / sizeof names[0]) ? names[kind] : "";
}

/* a settings field (@n bytes) checked as field @f into @out ("" none) */
static void saved(int f, const char *s, int n, char *out)
{
    char t[DV_CS_LEN + 1];

    if (!s) {
        out[0] = 0;
        return;
    }
    dv_cs_field(s, n, t);
    if (dv_cs_take(f, t, out))
        out[0] = 0;                     /* not good (a file from elsewhere): as not set */
}

void dv_cs_header(const char *ur, const char *r1, const char *r2, const char *my,
                  const char *note, const char *ft8_call, struct dv_cs_header *h)
{
    saved(DV_CS_UR, ur, DV_CS_LEN, h->ur);
    if (!h->ur[0])
        pad("CQCQCQ", 6, DV_CS_LEN, h->ur);
    saved(DV_CS_R1, r1, DV_CS_LEN, h->r1);
    saved(DV_CS_R2, r2, DV_CS_LEN, h->r2);
    if (dv_cs_pair(h->r1, h->r2))
        h->r2[0] = 0;                   /* not R1's gateway: none */
    if (!h->r1[0]) {
        pad("DIRECT", 6, DV_CS_LEN, h->r1);     /* simplex: both */
        pad("DIRECT", 6, DV_CS_LEN, h->r2);
    } else if (!h->r2[0]) {
        pad("", 0, DV_CS_LEN, h->r2);   /* the repeater alone (a local call): R2 blank */
    }
    saved(DV_CS_MY, my, DV_CS_LEN, h->my);
    if (!h->my[0] && ft8_call) {
        char t[12];
        int len = 0;

        while (len < 11 && ft8_call[len])
            len++;
        if (len <= DV_CS_LEN) {
            for (int i = 0; i < len; i++)
                t[i] = ft8_call[i];
            t[len] = 0;
            if (dv_cs_take(DV_CS_MY, t, h->my))
                h->my[0] = 0;
        }
    }
    saved(DV_CS_NOTE, note, DV_CS_NOTE_LEN, h->note);
    if (!h->note[0])
        pad("", 0, DV_CS_NOTE_LEN, h->note);
}
