/* The BBS's web page data: see bbs_json.h */
#include "bbs_json.h"
#include "lib.h"

void bbs_jw_init(struct bbs_jw *w, char *out, int size)
{
    w->out = out;
    w->size = out ? size : 0;
    w->n = 0;
    w->over = w->size <= 0;
    if (w->size > 0)
        out[0] = 0;
}

static void put(struct bbs_jw *w, const char *s, int n)
{
    if (w->over || n < 0 || w->n + n >= w->size) {
        w->over = 1;
        return;
    }
    memcpy(w->out + w->n, s, (unsigned)n);
    w->n += n;
}

void bbs_jw_raw(struct bbs_jw *w, const char *s)
{
    put(w, s, (int)strlen(s));
}

void bbs_jw_str(struct bbs_jw *w, const char *s, int max)
{
    static const char hex[] = "0123456789abcdef";

    put(w, "\"", 1);
    for (int i = 0; s && (max < 0 || i < max) && s[i] && !w->over; i++) {
        unsigned char c = (unsigned char)s[i];
        char e[6] = { '\\', 'u', '0', '0', hex[c >> 4], hex[c & 15] };

        if (c == '"' || c == '\\') {
            e[1] = (char)c;
            put(w, e, 2);
        } else if (c == '\r' || c == '\n' || c == '\t') {
            e[1] = c == '\r' ? 'r' : c == '\n' ? 'n' : 't';
            put(w, e, 2);
        } else if (c < 0x20 || c >= 0x7F) {
            put(w, e, 6);
        } else {
            put(w, (const char *)&s[i], 1);
        }
    }
    put(w, "\"", 1);
}

void bbs_jw_num(struct bbs_jw *w, long v)
{
    char t[16];

    put(w, t, format(t, sizeof t, "%ld", v));
}

int bbs_jw_end(struct bbs_jw *w)
{
    if (w->over) {
        if (w->size > 0)
            w->out[0] = 0;
        return -1;
    }
    w->out[w->n] = 0;
    return w->n;
}

/* ,"key": */
static void key(struct bbs_jw *w, const char *k, int first)
{
    if (!first)
        put(w, ",", 1);
    put(w, "\"", 1);
    bbs_jw_raw(w, k);
    put(w, "\":", 2);
}

static void kv_num(struct bbs_jw *w, const char *k, long v)
{
    key(w, k, 0);
    bbs_jw_num(w, v);
}

static void kv_str(struct bbs_jw *w, const char *k, const char *v, int max)
{
    key(w, k, 0);
    bbs_jw_str(w, v, max);
}

static void kv_utc(struct bbs_jw *w, int utc_min)
{
    char t[6];

    bbs_utc_text(t, utc_min);
    kv_str(w, "utc", t, -1);
}

static int clamp(int n, int max)
{
    return n < 0 ? 0 : n > max ? max : n;
}

int bbs_json_snap(const struct bbs_snap *s, char *out, int size)
{
    static const char *const card[] = { "reading", "ok", "none", "error" };
    struct bbs_jw w;
    int n;

    bbs_jw_init(&w, out, size);
    bbs_jw_raw(&w, "{\"started\":1,\"tx\":\"locked\"");
    kv_str(&w, "call", s->call, BBS_CALL);
    kv_num(&w, "call_state", s->call_state);
    kv_num(&w, "listening", !!s->listening);
    kv_num(&w, "hz", (long)s->hz);
    kv_num(&w, "allowed", !!s->allowed);
    kv_str(&w, "band", bbs_band_text(s->band), -1);
    kv_num(&w, "frames", (long)s->mon.frames);
    kv_num(&w, "requests", (long)s->mon.requests);
    key(&w, "heard", 0);
    bbs_jw_raw(&w, "[");
    n = clamp(s->mon.n_heard, BBS_HEARD);
    for (int i = 0; i < n; i++) {
        const struct bbs_heard *h = &s->mon.heard[i];

        put(&w, i ? ",{" : "{", i ? 2 : 1);
        key(&w, "age", 1);
        bbs_jw_num(&w, (long)(s->now_s - h->at_s));
        kv_utc(&w, h->utc_min);
        kv_num(&w, "to_us", !!h->to_us);
        kv_str(&w, "line", h->line, BBS_LINE);
        put(&w, "}", 1);
    }
    bbs_jw_raw(&w, "]");
    key(&w, "tries", 0);
    bbs_jw_raw(&w, "[");
    n = clamp(s->mon.n_tries, BBS_TRIES);
    for (int i = 0; i < n; i++) {
        const struct bbs_try *t = &s->mon.tries[i];

        put(&w, i ? ",{" : "{", i ? 2 : 1);
        key(&w, "from", 1);
        bbs_jw_str(&w, t->from, BBS_CALL);
        kv_num(&w, "count", t->count);
        kv_num(&w, "age", (long)(s->now_s - t->last_s));
        kv_utc(&w, t->utc_min);
        kv_num(&w, "answer", !!t->answer);
        put(&w, "}", 1);
    }
    bbs_jw_raw(&w, "]");
    kv_str(&w, "card", card[s->card < 4 ? s->card : 3], -1);
    kv_num(&w, "card_err", s->card_err);
    kv_num(&w, "bad_files", s->bad_files);
    kv_num(&w, "dropped", s->dropped);
    key(&w, "mail", 0);
    bbs_jw_raw(&w, "[");
    n = clamp(s->n_msgs, BBS_MSGS);
    for (int i = n - 1; i >= 0; i--) {  /* newest first */
        const struct bbs_head *h = &s->head[i];

        put(&w, i < n - 1 ? ",{" : "{", i < n - 1 ? 2 : 1);
        key(&w, "n", 1);
        bbs_jw_num(&w, h->number);
        kv_num(&w, "read", !!h->read);
        kv_str(&w, "from", h->from, (int)sizeof h->from);
        kv_str(&w, "to", h->to, (int)sizeof h->to);
        kv_str(&w, "subject", h->subject, (int)sizeof h->subject);
        put(&w, "}", 1);
    }
    bbs_jw_raw(&w, "]}");
    return bbs_jw_end(&w);
}

int bbs_json_msg(const o705_bbs_msg *m, char *out, int size)
{
    struct bbs_jw w;

    bbs_jw_init(&w, out, size);
    bbs_jw_raw(&w, "{\"n\":");
    bbs_jw_num(&w, m->number);
    kv_num(&w, "read", !!m->read);
    kv_str(&w, "from", m->from, (int)sizeof m->from);
    kv_str(&w, "to", m->to, (int)sizeof m->to);
    kv_str(&w, "subject", m->subject, (int)sizeof m->subject);
    kv_str(&w, "body", m->body, (int)sizeof m->body);
    bbs_jw_raw(&w, "}");
    return bbs_jw_end(&w);
}

int bbs_json_off(char *out, int size)
{
    struct bbs_jw w;

    bbs_jw_init(&w, out, size);
    bbs_jw_raw(&w, "{\"started\":0}");
    return bbs_jw_end(&w);
}
