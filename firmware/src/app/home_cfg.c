/* HOME.CSV: see home_cfg.h */
#include "home_cfg.h"
#include "lib.h"

#define LINE_MAX 400

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* @a and the NUL-terminated @b the same, case aside */
static int same_word(const char *a, int n, const char *b)
{
    int i = 0;

    for (; i < n && b[i]; i++)
        if (lower((unsigned char)a[i]) != lower((unsigned char)b[i]))
            return 0;
    return i == n && !b[i];
}

/* a code's digit: 0-9, A-D (a-d taken as A-D), else 0 */
static int code_digit(int c)
{
    if (c >= '0' && c <= '9')
        return c;
    if (c >= 'a' && c <= 'd')
        c -= 32;
    return c >= 'A' && c <= 'D' ? c : 0;
}

/* @in (@n bytes) as a string of code digits into @out (@max + 1): its length, or -1 */
static int digits(const char *in, int n, char *out, int min, int max)
{
    if (n < min || n > max)
        return -1;
    for (int i = 0; i < n; i++)
        if (!(out[i] = (char)code_digit((unsigned char)in[i])))
            return -1;
    out[n] = 0;
    return n;
}

/* a field: [@f, @f + @n) spaces dropped */
struct field {
    const char *f;
    int n;
};

static void trim(struct field *x)
{
    while (x->n && (*x->f == ' ' || *x->f == '\t'))
        x->f++, x->n--;
    while (x->n && (x->f[x->n - 1] == ' ' || x->f[x->n - 1] == '\t'))
        x->n--;
}

/* @line split at commas into at most @max fields, the last one the rest
 * of the line: the number found */
static int split(const char *line, struct field *out, int max)
{
    int k = 0;

    while (k < max) {
        const char *p = line;

        if (k < max - 1)
            while (*p && *p != ',')
                p++;
        else
            while (*p)
                p++;
        out[k].f = line;
        out[k].n = (int)(p - line);
        trim(&out[k]);
        k++;
        if (*p != ',')
            break;
        line = p + 1;
    }
    return k;
}

/* @x into @out (@max + 1): 0, or -1 if too long or with a control character */
static int copy(const struct field *x, char *out, int max)
{
    if (x->n > max)
        return -1;
    for (int i = 0; i < x->n; i++) {
        if ((unsigned char)x->f[i] < 0x20 || x->f[i] == 0x7F)
            return -1;
        out[i] = x->f[i];
    }
    out[x->n] = 0;
    return 0;
}

/* a decimal number: 0 and *@v, or -1 */
static int number(const struct field *x, uint32_t max, uint32_t *v)
{
    uint32_t r = 0;

    if (!x->n || x->n > 9)
        return -1;
    for (int i = 0; i < x->n; i++) {
        if (x->f[i] < '0' || x->f[i] > '9')
            return -1;
        r = r * 10 + (uint32_t)(x->f[i] - '0');
    }
    if (r > max)
        return -1;
    *v = r;
    return 0;
}

/* MHz, up to six decimals, as Hz: 0, or -1 */
static int mhz(const struct field *x, uint32_t *hz)
{
    uint32_t whole = 0, frac = 0, scale = 1000000;
    int i = 0, dot = 0;

    if (!x->n)
        return -1;
    for (; i < x->n; i++) {
        char c = x->f[i];

        if (c == '.' && !dot) {
            dot = 1;
        } else if (c >= '0' && c <= '9') {
            if (!dot) {
                whole = whole * 10 + (uint32_t)(c - '0');
                if (whole > 4000)
                    return -1;
            } else {
                if (scale == 1)
                    return -1;          /* finer than 1 Hz */
                scale /= 10;
                frac += (uint32_t)(c - '0') * scale;
            }
        } else {
            return -1;
        }
    }
    if (!whole && !frac)
        return -1;
    *hz = whole * 1000000 + frac;
    return 0;
}

static int is_host_char(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ||
           c == '_';
}

uint32_t home_ip_parse(const char *s)
{
    uint32_t ip = 0;

    for (int part = 0; part < 4; part++) {
        uint32_t v = 0;
        int n = 0;

        while (*s >= '0' && *s <= '9' && n < 4) {
            v = v * 10 + (uint32_t)(*s++ - '0');
            n++;
        }
        if (!n || n > 3 || v > 255)
            return 0;
        ip = ip << 8 | v;
        if (part < 3 && *s++ != '.')
            return 0;
    }
    return *s ? 0 : ip;
}

int home_url_parse(const char *url, struct home_url *u)
{
    const char *p;
    int n = 0;

    if (same_word(url, 8, "https://"))
        return -2;
    if (!same_word(url, 7, "http://"))
        return -1;
    for (p = url; *p; p++)
        if ((unsigned char)*p <= 0x20 || *p == 0x7F)
            return -1;                  /* no spaces, no control characters */
    p = url + 7;
    while (is_host_char((unsigned char)p[n]))
        n++;
    if (!n || n > HOME_HOST_MAX)
        return -1;
    memcpy(u->host, p, (unsigned)n);
    u->host[n] = 0;
    p += n;
    u->port = 80;
    if (*p == ':') {
        uint32_t v = 0;
        int k = 0;

        for (p++; *p >= '0' && *p <= '9' && k < 6; p++, k++)
            v = v * 10 + (uint32_t)(*p - '0');
        if (!k || !v || v > 65535)
            return -1;
        u->port = (uint16_t)v;
    }
    if (*p && *p != '/' && *p != '?')
        return -1;
    u->path = p;
    u->ip = home_ip_parse(u->host);
    return 0;
}

void home_mask_url(const char *url, char *out, int size)
{
    struct home_url u;

    if (home_url_parse(url, &u)) {
        format(out, size, "(not an http:// URL)");
        return;
    }
    format(out, size, "http://%s:%u%s", u.host, (unsigned)u.port, *u.path ? "/..." : "");
}

const char *home_type_name(int type)
{
    return type == HOME_GET ? "GET" : type == HOME_POST ? "POST" : type == HOME_MQTT ? "MQTT" : "?";
}

/* a "#keyword,..." line: 1 understood, -1 a setting not right, 0 a comment */
static int setting(const char *line, struct home_cfg *c)
{
    struct field f[6];
    uint32_t v, w;
    int n = split(line + 1, f, 6);

    if (n < 2)
        return 0;                       /* "# a comment" */
    if (same_word(f[0].f, f[0].n, "pin")) {
        char pin[HOME_PIN_MAX + 1];

        if (n != 2 || digits(f[1].f, f[1].n, pin, HOME_PIN_MIN, HOME_PIN_MAX) < 0)
            return -1;
        memcpy(c->pin, pin, sizeof pin);
        return 1;
    }
    if (same_word(f[0].f, f[0].n, "lockout")) {
        if (n != 3 || number(&f[1], 20, &v) || !v || number(&f[2], 1440, &w) || !w)
            return -1;
        c->lock_n = (int)v;
        c->lock_min = (int)w;
        return 1;
    }
    if (same_word(f[0].f, f[0].n, "freq")) {
        if (n != 2 || mhz(&f[1], &v))
            return -1;
        c->freq_hz = v;
        return 1;
    }
    if (same_word(f[0].f, f[0].n, "client")) {
        if (n != 2 || !f[1].n || copy(&f[1], c->client, HOME_CLIENT_MAX))
            return -1;
        return 1;
    }
    if (same_word(f[0].f, f[0].n, "mqtt")) {
        struct field rest[4];
        char host[HOME_HOST_MAX + 1], user[HOME_USER_MAX + 1] = "", pass[HOME_PASS_MAX + 1] = "";
        uint32_t port = 1883;
        int k;

        /* the password may hold commas: HOST,PORT,USER,PASSWORD-to-the-end */
        k = split(strchr(line, ',') + 1, rest, 4);
        if (k < 1 || !rest[0].n || copy(&rest[0], host, HOME_HOST_MAX))
            return -1;
        for (int i = 0; i < rest[0].n; i++)
            if (!is_host_char((unsigned char)rest[0].f[i]))
                return -1;
        if (k >= 2 && rest[1].n && (number(&rest[1], 65535, &port) || !port))
            return -1;
        if (k >= 3 && copy(&rest[2], user, HOME_USER_MAX))
            return -1;
        if (k >= 4 && copy(&rest[3], pass, HOME_PASS_MAX))
            return -1;
        if (pass[0] && !user[0])
            return -1;                  /* MQTT 3.1.1: no password without a user */
        memcpy(c->mqtt_host, host, sizeof host);
        memcpy(c->mqtt_user, user, sizeof user);
        memcpy(c->mqtt_pass, pass, sizeof pass);
        c->mqtt_port = (uint16_t)port;
        return 1;
    }
    return 0;                           /* not a keyword: a comment */
}

/* a code line into @e: 0, or -1 */
static int entry(const char *line, struct home_entry *e)
{
    struct field f[5];
    struct home_url u;
    int n = split(line, f, 5);

    if (n < 4 || digits(f[0].f, f[0].n, e->code, 1, HOME_CODE_MAX) < 0 || !f[1].n ||
        copy(&f[1], e->name, HOME_NAME_MAX))
        return -1;
    if (same_word(f[2].f, f[2].n, "GET"))
        e->type = HOME_GET;
    else if (same_word(f[2].f, f[2].n, "POST"))
        e->type = HOME_POST;
    else if (same_word(f[2].f, f[2].n, "MQTT"))
        e->type = HOME_MQTT;
    else
        return -1;
    if (!f[3].n || copy(&f[3], e->target, HOME_TARGET_MAX))
        return -1;
    e->payload[0] = 0;
    if (n == 5 && copy(&f[4], e->payload, HOME_PAYLOAD_MAX))
        return -1;
    if (e->type == HOME_MQTT) {
        for (const char *p = e->target; *p; p++)
            if (*p == '+' || *p == '#')
                return -1;              /* wildcards: not in a PUBLISH's topic */
    } else if (home_url_parse(e->target, &u)) {
        return -1;
    }
    return 0;
}

int home_cfg_parse(const char *text, struct home_cfg *c, int *bad, int *first_bad)
{
    static char line[LINE_MAX + 1];
    int skipped = 0, first = 0, no = 0;

    memset(c, 0, sizeof *c);
    c->lock_n = HOME_LOCK_N;
    c->lock_min = HOME_LOCK_MIN;
    format(c->client, sizeof c->client, "%s", HOME_CLIENT_DEFAULT);
    while (*text) {
        int n = 0, overlong = 0, r = 0;
        const char *p;

        while (*text && *text != '\n') {
            if (*text != '\r') {
                if (n < LINE_MAX)
                    line[n++] = *text;
                else
                    overlong = 1;
            }
            text++;
        }
        if (*text)
            text++;
        line[n] = 0;
        no++;
        for (p = line; *p == ' ' || *p == '\t'; p++)
            ;
        if (overlong) {
            r = -1;
        } else if (!*p) {
            r = 0;
        } else if (*p == '#') {
            r = setting(p, c) < 0 ? -1 : 0;
        } else {
            struct field f;

            f.f = p;
            for (f.n = 0; p[f.n] && p[f.n] != ','; f.n++)
                ;
            trim(&f);
            if (same_word(f.f, f.n, "code")) {
                r = 0;                  /* the header line */
            } else if (c->n >= HOME_N) {
                r = -1;
            } else if (entry(p, &c->e[c->n])) {
                r = -1;
            } else if (home_cfg_find(c, c->e[c->n].code) >= 0) {
                r = -1;                 /* given twice: the first kept */
            } else {
                c->n++;
            }
        }
        if (r < 0) {
            skipped++;
            if (!first)
                first = no;
        }
    }
    if (bad)
        *bad = skipped;
    if (first_bad)
        *first_bad = first;
    return c->n;
}

int home_cfg_find(const struct home_cfg *c, const char *code)
{
    for (int i = 0; i < c->n; i++)
        if (!strcmp(c->e[i].code, code))
            return i;
    return -1;
}
