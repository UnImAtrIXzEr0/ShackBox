/* APRS notices: see aprs_note.h. Nothing here transmits or tunes. */
#include "FreeRTOS.h"
#include "task.h"
#include "aprs_note.h"
#include "aprs_rx.h"
#include "gps.h"
#include "lib.h"
#include "page_mem.h"
#include "radio.h"
#include "settings.h"
#include "shackbox_aprsfreq.h"

struct seen {
    char call[APRS_CALL];
    uint8_t kind;
    uint32_t key;                       /* the frequency, or the message's sum */
    uint32_t at;
};

struct note_mem {
    char line[APRS_NOTE_LINE];
    int line_n;                         /* a frame waiting; 0 none */
    struct seen seen[APRS_NOTE_SEEN];
    uint32_t pos_seq;                   /* aprs_rx_pos read up to */
};

static struct note_mem *m;              /* the aprs task's */
static struct aprs_notice latest;       /* shared: under a critical section */

/* ------------------------------------------------------------ the parts */

int aprs_note_split(const char *t, int len, char src[APRS_CALL], char dst[APRS_CALL], int *info)
{
    int i = 0, k = 0;

    while (i < len && t[i] != '>') {
        if (k == APRS_CALL - 1 || t[i] == ':')
            return -1;
        src[k++] = t[i++];
    }
    src[k] = 0;
    if (!k || i == len)
        return -1;
    i++;
    k = 0;
    while (i < len && t[i] != ',' && t[i] != ':') {
        if (k == APRS_CALL - 1)
            return -1;
        dst[k++] = t[i++];
    }
    dst[k] = 0;
    while (i < len && t[i] != ':')
        i++;
    if (!k || i == len)
        return -1;
    *info = i + 1;
    return 0;
}

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

int aprs_note_same_call(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b))
        a++, b++;
    return !*a && !*b;
}

int aprs_note_msg(const char *info, int n, char to[APRS_CALL], char *text, int cap)
{
    int k = 0, i;

    if (n < 11 || info[0] != ':' || info[10] != ':')
        return -1;
    for (i = 1; i < 10; i++)
        if (info[i] != ' ' && k < APRS_CALL - 1)
            to[k++] = info[i];
    to[k] = 0;
    if (!k)
        return -1;
    info += 11;
    n -= 11;
    /* an acknowledgement or a rejection: not a message to show */
    if (n >= 4 && (!memcmp(info, "ack", 3) || !memcmp(info, "rej", 3))) {
        for (i = 3; i < n && ((info[i] >= '0' && info[i] <= '9') || (upper(info[i]) >= 'A' && upper(info[i]) <= 'Z'));
             i++)
            ;
        if (i > 3 && i - 3 <= 5 && (i == n || info[i] == '}'))
            return -1;                  /* "ack12", "rej3", "ack12}AB" */
    }
    for (k = 0; k < n && k < cap - 1 && info[k] != '{'; k++)
        text[k] = info[k] < ' ' || info[k] > '~' ? '?' : info[k];
    text[k] = 0;
    return k;
}

int aprs_note_mode(uint32_t khz, int dstar)
{
    if (dstar)
        return RADIO_DV;
    if (khz >= 28000)
        return RADIO_FM;                /* 10 m and up: the repeaters and simplex channels APRS names */
    return khz >= 10000 ? RADIO_USB : RADIO_LSB;
}

uint32_t aprs_note_dist_m(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    /* flat earth: north and east in metres (0.111195 m a micro-degree),
     * east by the cosine of the middle latitude (a series: within 1 % to
     * 70 degrees, enough to say "within 5 km"); whole metres, so a
     * distance rounds down by up to 2 m */
    int64_t r = ((int64_t)lat1 / 2 + lat2 / 2) * 18740 / 1000;  /* radians, Q30 (pi / 180e6 * 2^30) */
    int64_t r2 = r * r >> 30;
    int64_t c = (1LL << 30) - r2 / 2 + (r2 * r2 >> 30) / 24;  /* cos, Q30 (integers: any task) */
    int64_t dn = ((int64_t)lat2 - lat1) * 111195 / 1000000;
    int64_t de = ((int64_t)lon2 - lon1) * 111195 / 1000000 * (c > 0 ? c : 0) >> 30;
    uint64_t d2 = (uint64_t)(dn * dn + de * de), d, x;

    if (d2 > 1000000000000ull)
        return 1000000000u;             /* past 1000 km */
    /* the integer square root, by Newton from above */
    for (d = d2, x = (d2 + 1) / 2; x < d;)
        d = x, x = (x + d2 / x) / 2;
    return (uint32_t)d;
}

void aprs_note_freq_text(char *t, int size, const struct aprs_notice *n)
{
    char shift[16] = "", tone[12] = "";
    uint32_t a = (uint32_t)(n->offset_khz < 0 ? -(int64_t)n->offset_khz : n->offset_khz);

    if (n->offset_known && n->offset_khz)
        format(shift, sizeof shift, " %c%u.%03u", n->offset_khz < 0 ? '-' : '+', (unsigned)(a / 1000),
               (unsigned)(a % 1000));
    if (n->tone_kind == 1)
        format(tone, sizeof tone, " T%d.%d", n->tone / 10, n->tone % 10);
    else if (n->tone_kind == 2)
        format(tone, sizeof tone, " D%03d", n->tone);
    else if (n->tone_kind == 3)
        format(tone, sizeof tone, " 1750");
    format(t, size, "%u.%03u MHz%s%s", (unsigned)(n->khz / 1000), (unsigned)(n->khz % 1000), shift, tone);
}

/* ------------------------------------------------------------ notices */

static uint32_t sum(const char *t)
{
    uint32_t h = 2166136261u;

    while (*t)
        h = (h ^ (uint8_t)*t++) * 16777619u;
    return h;
}

/* 1 if this one was noticed within APRS_NOTE_AGAIN_S (else remembered) */
static int seen_before(const char *call, int kind, uint32_t key, uint32_t now)
{
    struct seen *o = &m->seen[0];

    for (int i = 0; i < APRS_NOTE_SEEN; i++) {
        struct seen *s = &m->seen[i];

        if (s->kind == kind && s->key == key && aprs_note_same_call(s->call, call) &&
            now - s->at < APRS_NOTE_AGAIN_S)
            return 1;
        if (s->at < o->at || !s->kind)
            o = s;                      /* the oldest (or a free one) makes room */
    }
    memset(o, 0, sizeof *o);
    memcpy(o->call, call, APRS_CALL);
    o->kind = (uint8_t)kind;
    o->key = key;
    o->at = now ? now : 1;
    return 0;
}

static void publish(struct aprs_notice *n)
{
    taskENTER_CRITICAL();
    n->seq = latest.seq + 1;
    latest = *n;
    taskEXIT_CRITICAL();
}

static void note_frame(const char *t, int len, uint32_t now)
{
    char src[APRS_CALL], dst[APRS_CALL], to[APRS_CALL];
    struct sbx_aprs_freq f;
    struct aprs_notice n;
    int info, k;

    if (aprs_note_split(t, len, src, dst, &info))
        return;
    memset(&n, 0, sizeof n);
    memcpy(n.call, src, APRS_CALL);
    /* a message to my call */
    if ((k = aprs_note_msg(t + info, len - info, to, n.text, sizeof n.text)) >= 0) {
        struct settings s;
        char me[sizeof s.ft8_call + 1];

        settings_get(&s);
        memcpy(me, s.ft8_call, sizeof s.ft8_call);
        me[sizeof s.ft8_call] = 0;
        if (me[0] && aprs_note_same_call(to, me) && !seen_before(src, AN_MSG, sum(n.text), now)) {
            n.kind = AN_MSG;
            publish(&n);
            return;
        }
    }
    /* a frequency */
    memset(&f, 0, sizeof f);
    if (sbx_aprs_freq(dst, (const uint8_t *)t + info, len - info, &f) && f.khz &&
        !seen_before(src, AN_FREQ, f.khz, now)) {
        memset(n.text, 0, sizeof n.text);
        n.kind = AN_FREQ;
        n.khz = f.khz;
        n.mode = aprs_note_mode(f.khz, f.dstar);
        n.offset_known = f.offset_known;
        n.offset_khz = f.offset_khz;
        n.tone_kind = f.tone_kind;
        n.tone = f.tone;
        n.qsy = f.source == SBX_AFREQ_QSY;
        for (k = 0; k < (int)sizeof f.name && f.name[k]; k++)
            n.text[k] = f.name[k];
        publish(&n);
    }
}

/* the positions heard since the last look: one within APRS_NOTE_NEAR_M */
static void note_positions(uint32_t now)
{
    uint32_t top = aprs_rx_pos_seq();
    struct aprs_pos p;
    struct aprs_notice n;

    if (top - m->pos_seq > APRS_POS_N)
        m->pos_seq = top - APRS_POS_N;
    for (; m->pos_seq != top; m->pos_seq++) {
        uint32_t d;

        if (!(gps.on && gps.fix) || aprs_rx_pos(m->pos_seq, &p))
            continue;
        d = aprs_note_dist_m(gps.lat_e6, gps.lon_e6, p.lat_e6, p.lon_e6);
        if (d > APRS_NOTE_NEAR_M || seen_before(p.call, AN_NEAR, 0, now))
            continue;
        memset(&n, 0, sizeof n);
        n.kind = AN_NEAR;
        memcpy(n.call, p.call, APRS_CALL);
        n.dist_m = d;
        publish(&n);
    }
}

/* ------------------------------------------------------------ the task */

void aprs_note_begin(void)
{
    if (!m && (m = page_mem_take(sizeof *m, "APRS notices")) != 0) {
        memset(m, 0, sizeof *m);
        m->pos_seq = aprs_rx_pos_seq();
    }
}

void aprs_note_end(void)
{
    if (m)
        vPortFree(m);
    m = 0;
}

void aprs_note_frame(const char *tnc2, int len)
{
    if (!m || m->line_n || len <= 0)
        return;
    if (len > APRS_NOTE_LINE)
        len = APRS_NOTE_LINE;
    memcpy(m->line, tnc2, (size_t)len);
    m->line_n = len;
}

void aprs_note_poll(uint32_t now_s)
{
    if (!m)
        return;
    if (m->line_n) {
        note_frame(m->line, m->line_n, now_s);
        m->line_n = 0;
    }
    note_positions(now_s);
}

uint32_t aprs_note_latest(struct aprs_notice *out)
{
    taskENTER_CRITICAL();
    *out = latest;
    taskEXIT_CRITICAL();
    return out->seq;
}
