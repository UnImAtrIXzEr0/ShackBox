/* A pack's manifest, PACK.TXT: see pack.h */
#include "pack.h"
#include "lib.h"

static const char *const kinds[] = { 0, "lang", "fonts", "icons", "themes" };

enum { F_NAME, F_VERSION, F_AUTHOR, F_LICENCE, F_KIND, FIELDS };

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* @a (@n bytes) is @word, case ignored */
static int same(const unsigned char *a, int n, const char *word)
{
    int i;

    for (i = 0; i < n && word[i]; i++)
        if (lower(a[i]) != lower((unsigned char)word[i]))
            return 0;
    return i == n && !word[i];
}

/* the bytes of the whole character at @s (@n left): 1 for ASCII, 2..4 for
 * UTF-8 in its shortest form, not a surrogate, at most U+10FFFF; 0 if not */
static int char_len(const unsigned char *s, int n)
{
    unsigned c = s[0], v, min;
    int k;

    if (c < 0x80)
        return 1;
    if (c >= 0xC2 && c <= 0xDF)
        k = 2, min = 0x80;
    else if (c >= 0xE0 && c <= 0xEF)
        k = 3, min = 0x800;
    else if (c >= 0xF0 && c <= 0xF4)
        k = 4, min = 0x10000;
    else
        return 0;
    if (n < k)
        return 0;
    v = c & (0x3Fu >> (k - 1));
    for (int i = 1; i < k; i++) {
        if ((s[i] & 0xC0) != 0x80)
            return 0;
        v = v << 6 | (s[i] & 0x3Fu);
    }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
        return 0;
    return k;
}

static int is_space(int c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static int fail(struct pack *p, int e)
{
    memset(p, 0, sizeof *p);
    return e;
}

int pack_parse(const char *text, int n, struct pack *p)
{
    const unsigned char *t = (const unsigned char *)text;
    char *room[FIELDS] = { p->name, p->version, p->author, p->licence, 0 };
    const int size[FIELDS] = { sizeof p->name, sizeof p->version, sizeof p->author,
                               sizeof p->licence, 0 };
    int i = 0, seen = 0;

    memset(p, 0, sizeof *p);
    if (!text || n < 0)
        return PACK_E_NOFILE;
    if (n > PACK_MAX)
        return PACK_E_TOOBIG;
    if (n >= 3 && t[0] == 0xEF && t[1] == 0xBB && t[2] == 0xBF)
        i = 3;                          /* a UTF-8 byte order mark */
    while (i < n) {
        int s = i, e, eq, ks, ke, vs, ve, f;

        while (i < n && t[i] != '\n') {
            int k = t[i] == '\t' || t[i] == '\r' ? 1 : t[i] < 0x20 || t[i] == 0x7F ? 0 : char_len(t + i, n - i);

            if (!k)
                return fail(p, PACK_E_BINARY);
            i += k;
        }
        e = i;
        if (i < n)
            i++;                        /* past the '\n' */
        while (e > s && is_space(t[e - 1]))
            e--;
        if (e - s > PACK_LINE)
            return fail(p, PACK_E_LONG);
        while (s < e && is_space(t[s]))
            s++;
        if (s == e || t[s] == '#')
            continue;                   /* blank, or a comment */
        for (eq = s; eq < e && t[eq] != '='; eq++)
            ;
        if (eq == e)
            return fail(p, PACK_E_SYNTAX);
        for (ks = s, ke = eq; ke > ks && is_space(t[ke - 1]); ke--)
            ;
        if (ke == ks)
            return fail(p, PACK_E_SYNTAX);
        for (vs = eq + 1, ve = e; vs < ve && is_space(t[vs]); vs++)
            ;
        if (same(t + ks, ke - ks, "NAME"))
            f = F_NAME;
        else if (same(t + ks, ke - ks, "VERSION"))
            f = F_VERSION;
        else if (same(t + ks, ke - ks, "AUTHOR"))
            f = F_AUTHOR;
        else if (same(t + ks, ke - ks, "LICENCE") || same(t + ks, ke - ks, "LICENSE"))
            f = F_LICENCE;
        else if (same(t + ks, ke - ks, "KIND"))
            f = F_KIND;
        else
            continue;                   /* a key a later version knows */
        if (seen & 1 << f)
            return fail(p, PACK_E_TWICE);
        seen |= 1 << f;
        if (ve == vs)
            return fail(p, PACK_E_VALUE);
        for (int k = vs; k < ve; k++)
            if (t[k] == '\t' || t[k] == '\r')
                return fail(p, PACK_E_VALUE);
        if (f == F_KIND) {
            for (int k = 1; k < (int)(sizeof kinds / sizeof kinds[0]); k++)
                if (same(t + vs, ve - vs, kinds[k]))
                    p->kind = (enum pack_kind)k;
            if (!p->kind)
                return fail(p, PACK_E_KIND);
            continue;
        }
        if (ve - vs >= size[f])
            return fail(p, PACK_E_VALUE);
        memcpy(room[f], t + vs, (unsigned)(ve - vs));
        room[f][ve - vs] = 0;
    }
    if (seen != (1 << FIELDS) - 1)
        return fail(p, PACK_E_MISSING);
    return 0;
}

int pack_use(const char *text, int n, enum pack_kind want, struct pack *p)
{
    int r = pack_parse(text, n, p);

    if (r)
        return r;
    if (p->kind != want)
        return fail(p, PACK_E_WRONG);
    return 0;
}

const char *pack_kind_name(int kind)
{
    return kind > 0 && kind < (int)(sizeof kinds / sizeof kinds[0]) ? kinds[kind] : "?";
}

const char *pack_error(int e)
{
    static const char *const why[] = {
        "ok", "no PACK.TXT", "too big", "not text", "a line too long", "a line not KEY=VALUE",
        "a value empty or too long", "a key twice", "a key missing", "an unknown KIND",
        "another kind of pack",
    };

    return e >= 0 && e < (int)(sizeof why / sizeof why[0]) ? why[e] : "?";
}
