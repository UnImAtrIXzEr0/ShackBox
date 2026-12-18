/* A stand-in for shackbox-modes' emergency functions (shackbox_emergency.h,
 * the rules in docs/EMERGENCY_MODE.md and the library's docs/EMERGENCY.md),
 * for the simulator (sim.mk takes every .c file in sim/) and for the host test
 * tests/test_emg.c when no PC build of the library is there (src/Makefile
 * TEST_SRC_emg: with one, the test runs on the library itself).
 *
 * It follows the documented rules closely enough for the page and the
 * glue to be tried: the quick presses (holds never count, judged at each
 * release), the net list's checks, the log's 64 entries refusing when
 * full, the battery's "unknown until 6 samples over 15 minutes". It is
 * not the library: the real answers come from the radio's build. Only the
 * functions the firmware calls are here. Nothing transmits. */
#include <stdint.h>
#include "lib.h"
#include "shackbox_emergency.h"

/* ------------------------------------------------------------ activation */

static struct sbx_emg_config cfg = { 5, { 0 }, 3000, 400, 800, 15, 10000, 1000 };
static int run, is_down, have_edge, st;
static uint32_t first_ms, down_ms, up_ms, edge_ms, opened_ms;

int sbx_emg_init(const struct sbx_emg_config *c)
{
    if (c) {
        if (c->presses != 4 && c->presses != 5)
            return -1;
        if (!c->window_ms || !c->max_press_ms || !c->max_gap_ms || c->confirm_timeout_ms < 2000
            || c->confirm_timeout_ms > 60000)
            return -2;
        cfg = *c;
    }
    run = is_down = have_edge = st = 0;
    return 0;
}

int sbx_emg_key(uint32_t t, int down)
{
    if (have_edge && t - edge_ms < cfg.debounce_ms)
        return 0;                       /* bounce */
    have_edge = 1;
    edge_ms = t;
    if (st)
        return 0;                       /* a screen up, or in emergency mode */
    if (down) {
        if (is_down)
            return 0;
        is_down = 1;
        if (run && (t - up_ms > cfg.max_gap_ms || t - first_ms > cfg.window_ms))
            run = 0;
        if (!run)
            first_ms = t;
        down_ms = t;
        return 0;
    }
    if (!is_down)
        return 0;
    is_down = 0;
    if (t - down_ms > cfg.max_press_ms) {
        run = 0;                        /* a hold: never counted, the run gone */
        return 0;
    }
    run++;
    up_ms = t;
    if (run >= cfg.presses && down_ms - first_ms <= cfg.window_ms) {
        run = 0;
        st = 1;
        opened_ms = t;
        return 1;
    }
    return 0;
}

int sbx_emg_cancel(void)
{
    int was = st == 1;

    if (was)
        st = 0;
    return was;
}

int sbx_emg_state(void)
{
    return st;
}

/* ------------------------------------------------------------ net list */

static struct sbx_emg_net nets[32];
static int n_nets;
static const char *const mode_names[] = {
    "FM", "NFM", "AM", "USB", "LSB", "CW", "RTTY", "DV", "DMR", "YSF", "P25", "NXDN", "M17", "PKT",
};

const char *sbx_emg_mode_name(uint8_t code)
{
    return code < sizeof mode_names / sizeof mode_names[0] ? mode_names[code] : "";
}

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int same(const char *a, int n, const char *b)
{
    int i = 0;

    for (; i < n && b[i]; i++)
        if (up(a[i]) != up(b[i]))
            return 0;
    return i == n && !b[i];
}

/* a whole number in @s[0..n), signed if @sign; 0 and *v, or -1 */
static int whole(const char *s, int n, int sign, int64_t *v)
{
    int neg = 0, i = 0;

    *v = 0;
    if (sign && n && (s[0] == '+' || s[0] == '-'))
        neg = s[i++] == '-';
    if (i >= n || n - i > 10)
        return -1;
    for (; i < n; i++) {
        if (s[i] < '0' || s[i] > '9')
            return -1;
        *v = *v * 10 + (s[i] - '0');
    }
    if (neg)
        *v = -*v;
    return 0;
}

static int fail(struct sbx_emg_error *err, uint32_t line, int field, int kind)
{
    if (err) {
        err->line = line;
        err->field = (uint8_t)field;
        err->kind = (uint8_t)kind;
        err->reserved = 0;
    }
    n_nets = 0;
    return -1;
}

int sbx_emg_nets_load(const uint8_t *data, uint32_t len, struct sbx_emg_error *err)
{
    const char *p = (const char *)data, *end = p + len;
    uint32_t line = 0;
    int header = 0;

    n_nets = 0;
    if (len >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
        p += 3;
    while (p < end) {
        const char *e = p, *f[6], *q;
        int fl[6], k = 0, n;
        struct sbx_emg_net *net;
        int64_t v;

        while (e < end && *e != '\n')
            e++;
        line++;
        q = p;
        p = e < end ? e + 1 : end;
        if (e > q && e[-1] == '\r')
            e--;
        if (e - q > 160)
            return fail(err, line, 0, SBX_EMG_NET_E_LINE_TOO_LONG);
        for (const char *c = q; c < e; c++) {
            if (*c == '"')
                return fail(err, line, 0, SBX_EMG_NET_E_QUOTE);
            if ((uint8_t)*c < 0x20 || (uint8_t)*c > 0x7E)
                return fail(err, line, 0, SBX_EMG_NET_E_NOT_PRINTABLE);
        }
        {
            const char *c = q;

            while (c < e && *c == ' ')
                c++;
            if (c == e || *c == '#')
                continue;
        }
        /* the fields, trimmed */
        for (const char *c = q; k < 6;) {
            const char *s = c, *t;

            while (c < e && *c != ',')
                c++;
            t = c;
            while (s < t && *s == ' ')
                s++;
            while (t > s && t[-1] == ' ')
                t--;
            f[k] = s;
            fl[k++] = (int)(t - s);
            if (c >= e)
                break;
            c++;
            if (k == 6)
                return fail(err, line, 0, SBX_EMG_NET_E_FIELD_COUNT);
        }
        if (k != 6)
            return fail(err, line, 0, header ? SBX_EMG_NET_E_FIELD_COUNT : SBX_EMG_NET_E_BAD_HEADER);
        if (!header) {
            static const char *const names[6] = { "name", "freq_hz", "mode", "tone", "offset_hz", "schedule" };

            for (int i = 0; i < 6; i++)
                if (!same(f[i], fl[i], names[i]))
                    return fail(err, line, i + 1, SBX_EMG_NET_E_BAD_HEADER);
            header = 1;
            continue;
        }
        if (n_nets >= 32)
            return fail(err, line, 0, SBX_EMG_NET_E_TOO_MANY_NETS);
        net = &nets[n_nets];
        memset(net, 0, sizeof *net);
        if (fl[0] < 1 || fl[0] > 16)
            return fail(err, line, 1, SBX_EMG_NET_E_BAD_NAME);
        for (int i = 0; i < n_nets; i++)
            if (same(f[0], fl[0], nets[i].name))
                return fail(err, line, 1, SBX_EMG_NET_E_DUPLICATE_NAME);
        memcpy(net->name, f[0], (unsigned)fl[0]);
        if (whole(f[1], fl[1], 0, &v) || v < 100000 || v > 1300000000)
            return fail(err, line, 2, SBX_EMG_NET_E_BAD_FREQUENCY);
        net->freq_hz = (uint32_t)v;
        for (n = 0; n < (int)(sizeof mode_names / sizeof mode_names[0]); n++)
            if (same(f[2], fl[2], mode_names[n]))
                break;
        if (n == (int)(sizeof mode_names / sizeof mode_names[0]))
            return fail(err, line, 3, SBX_EMG_NET_E_BAD_MODE);
        net->mode = (uint8_t)n;
        if (fl[3]) {                    /* ddd.d */
            int64_t w, d;

            if (fl[3] < 3 || f[3][fl[3] - 2] != '.' || whole(f[3], fl[3] - 2, 0, &w)
                || whole(f[3] + fl[3] - 1, 1, 0, &d) || w * 10 + d < 600 || w * 10 + d > 2600)
                return fail(err, line, 4, SBX_EMG_NET_E_BAD_TONE);
            if (n > 1)
                return fail(err, line, 4, SBX_EMG_NET_E_TONE_NOT_ALLOWED);
            net->tone_dhz = (uint16_t)(w * 10 + d);
        }
        if (fl[4]) {
            if (whole(f[4], fl[4], 1, &v) || v > 100000000 || v < -100000000)
                return fail(err, line, 5, SBX_EMG_NET_E_BAD_OFFSET);
            if (n >= 2 && n <= 6)
                return fail(err, line, 5, SBX_EMG_NET_E_OFFSET_NOT_ALLOWED);
            net->offset_hz = (int32_t)v;
        }
        if (fl[5] > 32)
            return fail(err, line, 6, SBX_EMG_NET_E_BAD_SCHEDULE);
        memcpy(net->schedule, f[5], (unsigned)fl[5]);
        n_nets++;
    }
    if (!header)
        return fail(err, line ? line : 1, 0, SBX_EMG_NET_E_NO_HEADER);
    return n_nets;
}

int sbx_emg_nets_count(void)
{
    return n_nets;
}

int sbx_emg_net_get(uint32_t i, struct sbx_emg_net *out)
{
    if (i >= (uint32_t)n_nets)
        return -1;
    *out = nets[i];
    return 0;
}

/* ------------------------------------------------------------ net log */

static struct {
    struct sbx_emg_entry e;
    char station[16], net[18], text[66];
} lg[64];
static int n_lg;
static char me[16];
static const char *const kinds[] = {
    "CHECK-IN", "CHECK-OUT", "ROUTINE", "WELFARE", "PRIORITY", "EMERGENCY", "NOTE",
};

void sbx_emg_log_set_call(const char *call)
{
    int i = 0;

    for (; call && call[i] && i < (int)sizeof me - 1; i++)
        me[i] = call[i];
    me[i] = 0;
}

static int text_ok(const char *s, int max)
{
    int n = 0;

    for (; s && s[n]; n++)
        if (n >= max || (uint8_t)s[n] < 0x20 || (uint8_t)s[n] > 0x7E)
            return 0;
    return 1;
}

int sbx_emg_log_add(const struct sbx_emg_entry *e)
{
    static const uint8_t days[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    uint32_t y = e->date / 10000, m = e->date / 100 % 100, d = e->date % 100;
    int letters = 0, digits = 0, i;

    if (y < 1900 || y > 2099 || m < 1 || m > 12 || d < 1 || d > days[m - 1]
        || (m == 2 && d == 29 && !((y % 4 == 0 && y % 100) || y % 400 == 0)))
        return -1;
    if (e->time / 10000 > 23 || e->time / 100 % 100 > 59 || e->time % 100 > 59)
        return -2;
    for (i = 0; e->station && e->station[i]; i++) {
        char c = e->station[i];

        letters += (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        digits += c >= '0' && c <= '9';
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '/'))
            return -3;
    }
    if (!letters || !digits || i > 15)
        return -3;
    if (n_lg >= 64)
        return -4;
    if (!text_ok(e->text, 64) || !text_ok(e->net, 16))
        return -5;
    if (e->source > 1 || e->kind > 6 || e->mode > 13)
        return -6;
    lg[n_lg].e = *e;
    strcpy(lg[n_lg].station, e->station);
    strcpy(lg[n_lg].net, e->net ? e->net : "");
    strcpy(lg[n_lg].text, e->text ? e->text : "");
    return ++n_lg;
}

int sbx_emg_log_count(void)
{
    return n_lg;
}

void sbx_emg_log_clear(void)
{
    n_lg = 0;
}

int sbx_emg_log_adif_header(char *buf, uint32_t cap)
{
    int n = format(buf, (int)cap, "ShackBox emergency net log\r\n<ADIF_VER:5>3.1.4 <PROGRAMID:8>ShackBox <EOH>\r\n");

    return n >= (int)cap ? -2 : n;
}

int sbx_emg_log_adif(uint32_t i, char *buf, uint32_t cap)
{
    char f[24], c[96];
    int n;

    if (i >= (uint32_t)n_lg)
        return -1;
    format(f, sizeof f, "%lu.%06lu", (unsigned long)(lg[i].e.freq_hz / 1000000),
           (unsigned long)(lg[i].e.freq_hz % 1000000));
    format(c, sizeof c, "%s NET=%s MODE=%s TIME=%s: %s", kinds[lg[i].e.kind], lg[i].net,
           sbx_emg_mode_name(lg[i].e.mode), lg[i].e.source ? "CLOCK" : "GPS", lg[i].text);
    n = format(buf, (int)cap, "<CALL:%d>%s <QSO_DATE:8>%lu <TIME_ON:6>%06lu <FREQ:%d>%s <MODE:%d>%s "
               "<STATION_CALLSIGN:%d>%s <COMMENT:%d>%s <EOR>", (int)strlen(lg[i].station), lg[i].station,
               (unsigned long)lg[i].e.date, (unsigned long)lg[i].e.time, (int)strlen(f), f,
               (int)strlen(sbx_emg_mode_name(lg[i].e.mode)), sbx_emg_mode_name(lg[i].e.mode),
               (int)strlen(me), me, (int)strlen(c), c);
    return n >= (int)cap ? -2 : n;
}

int sbx_emg_log_text(uint32_t i, char *buf, uint32_t cap)
{
    const struct sbx_emg_entry *e;
    int n;

    if (i >= (uint32_t)n_lg)
        return -1;
    e = &lg[i].e;
    n = format(buf, (int)cap, "%04lu-%02lu-%02lu %02lu:%02lu:%02luZ %s | #%d | %s | %lu.%06lu MHz %s | %s | %s | %s",
               (unsigned long)(e->date / 10000), (unsigned long)(e->date / 100 % 100), (unsigned long)(e->date % 100),
               (unsigned long)(e->time / 10000), (unsigned long)(e->time / 100 % 100), (unsigned long)(e->time % 100),
               e->source ? "CLOCK" : "GPS", (int)i + 1, lg[i].net[0] ? lg[i].net : "-",
               (unsigned long)(e->freq_hz / 1000000), (unsigned long)(e->freq_hz % 1000000),
               sbx_emg_mode_name(e->mode), lg[i].station, kinds[e->kind], lg[i].text);
    return n >= (int)cap ? -2 : n;
}

/* ------------------------------------------------ the list and log in lent memory
 *
 * The page uses the library's list and log in memory it lends
 * (sbx_emg_work_* and the *_in functions). The stand-in keeps its one
 * list and log as above; an area made by sbx_emg_work_init stands for
 * them (a mark in its first bytes, taken off by done), so the calls behave
 * as the library's: a NULL or unmade area is refused. */
#define WORK_MARK 0x57474D45u           /* "EMGW" */
#define WORK_SIZE 64u

static int made(void *work)
{
    uint32_t m;

    if (!work)
        return 0;
    memcpy(&m, work, sizeof m);
    return m == WORK_MARK;
}

uint32_t sbx_emg_work_size(void)
{
    return WORK_SIZE;
}

int sbx_emg_work_init(void *mem, uint32_t len)
{
    uint32_t m = WORK_MARK;

    if (!mem)
        return -1;
    if (len < WORK_SIZE)
        return -2;
    memcpy(mem, &m, sizeof m);
    sbx_emg_nets_load((const uint8_t *)"", 0, 0);   /* an empty list and log, no call */
    sbx_emg_log_clear();
    sbx_emg_log_set_call("");
    return 0;
}

void sbx_emg_work_done(void *work)
{
    if (made(work))
        memset(work, 0, sizeof(uint32_t));
}

int sbx_emg_nets_load_in(void *work, const uint8_t *data, uint32_t len, struct sbx_emg_error *err)
{
    return made(work) ? sbx_emg_nets_load(data, len, err) : SBX_EMG_BAD_WORK;
}

int sbx_emg_nets_count_in(void *work)
{
    return made(work) ? sbx_emg_nets_count() : SBX_EMG_BAD_WORK;
}

int sbx_emg_net_get_in(void *work, uint32_t i, struct sbx_emg_net *out)
{
    return made(work) ? sbx_emg_net_get(i, out) : SBX_EMG_BAD_WORK;
}

void sbx_emg_log_set_call_in(void *work, const char *call)
{
    if (made(work))
        sbx_emg_log_set_call(call);
}

int sbx_emg_log_add_in(void *work, const struct sbx_emg_entry *e)
{
    return made(work) ? sbx_emg_log_add(e) : SBX_EMG_BAD_WORK;
}

int sbx_emg_log_count_in(void *work)
{
    return made(work) ? sbx_emg_log_count() : SBX_EMG_BAD_WORK;
}

void sbx_emg_log_clear_in(void *work)
{
    if (made(work))
        sbx_emg_log_clear();
}

int sbx_emg_log_adif_in(void *work, uint32_t i, char *buf, uint32_t cap)
{
    return made(work) ? sbx_emg_log_adif(i, buf, cap) : SBX_EMG_BAD_WORK;
}

int sbx_emg_log_text_in(void *work, uint32_t i, char *buf, uint32_t cap)
{
    return made(work) ? sbx_emg_log_text(i, buf, cap) : SBX_EMG_BAD_WORK;
}

/* ------------------------------------------------------------ battery */

static uint32_t bt[32];
static uint16_t bl[32];
static int nb, charging;

void sbx_emg_batt_reset(void)
{
    nb = charging = 0;
}

void sbx_emg_batt_sample(uint32_t t_s, uint16_t permille)
{
    if (permille > 1000)
        permille = 1000;
    if (nb && (t_s < bt[nb - 1] || permille >= bl[nb - 1] + 30)) {
        charging = permille >= bl[nb - 1] + 30;
        nb = 0;                         /* backwards, or charging: over */
    }
    while (nb && (nb == 32 || t_s - bt[0] > 7200)) {
        memmove(bt, bt + 1, sizeof bt[0] * (unsigned)(nb - 1));
        memmove(bl, bl + 1, sizeof bl[0] * (unsigned)(nb - 1));
        nb--;
    }
    if (nb && permille < bl[nb - 1])
        charging = 0;
    bt[nb] = t_s;
    bl[nb++] = permille;
}

int sbx_emg_batt_estimate(uint32_t *minutes)
{
    uint32_t span, drop, m;

    if (minutes)
        *minutes = 0;
    if (charging)
        return 1;
    if (nb < 6 || (span = bt[nb - 1] - bt[0]) < 900)
        return 0;
    drop = bl[0] > bl[nb - 1] ? bl[0] - bl[nb - 1] : 0;
    if (drop < 20) {                    /* less than 2 %: a lower bound */
        m = (uint32_t)((uint64_t)bl[nb - 1] * span / 20 / 60);
        if (minutes)
            *minutes = m;
        return 2;
    }
    m = (uint32_t)((uint64_t)bl[nb - 1] * span / drop / 60);
    if (minutes)
        *minutes = m;
    return 3;
}
