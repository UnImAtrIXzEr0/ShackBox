/* The screen simulator's contest engine (docs/SIMULATOR.md): a stand-in for
 * shackbox-modes' (include/shackbox_contest.h, crates/contest), which the
 * simulator does not link. Small and simple, for the screens only: each
 * station once under the rules' dupe scope, the rules' points by kind of
 * mode, a multiplier per its scope, the exchange checked field by field
 * (contest.c's checks), Field Day's power multiplier, no bonus. Its
 * Cabrillo lines are the library's layout but not its code: the library
 * is what the radio runs and what the host test checks when it is built
 * for the PC (src/Makefile SBX_MODES_HOST_LIB); the host test uses this
 * only for what does not depend on the scoring (the export's parts).
 * Nothing here keys. */
#include <stdint.h>
#include "contest.h"
#include "lib.h"
#include "pota.h"
#include "shackbox_contest.h"

#define N CONTEST_N

static struct {
    char call[14], band[6], mode[8], sent[24], rcvd[24];
    uint32_t date, time, hz;
    int out;
} fq[N];
static int fn;
static sbx_contest_rules rules;
static struct contest_preset fp;        /* the rules as a preset, for contest_exch_check */
static int fd, fd_mult = 1, fd_ok;
static char fd_class[4];

static void copy(char *d, int size, const char *s)
{
    int i = 0;

    for (; s && s[i] && i < size - 1; i++)
        d[i] = s[i];
    d[i] = 0;
}

static void set_rules(const sbx_contest_rules *r)
{
    rules = *r;
    memset(&fp, 0, sizeof fp);
    fp.rules = *r;
    fn = 0;
}

void sbx_contest_field_day(void)
{
    set_rules(&contest_preset(CONTEST_FD)->rules);
    fd = 1;
    fd_mult = 1;
    fd_ok = 0;
}

int sbx_contest_define(const sbx_contest_rules *r)
{
    if (!r || r->fields > 6 || (r->mult_field >= 0 && r->mult_field >= r->fields))
        return 0;
    set_rules(r);
    fd = 0;
    return 1;
}

void sbx_contest_clear(void)
{
    fn = 0;
}

uint32_t sbx_contest_count(void)
{
    return (uint32_t)fn;
}

static int same(int i, const char *call, const char *band, const char *mode, int scope)
{
    if (strcmp(fq[i].call, call))
        return 0;
    if (scope == SBX_SCOPE_ONCE)
        return 1;
    if (strcmp(fq[i].band, band))
        return 0;
    return scope == SBX_SCOPE_BAND || contest_group(fq[i].mode) == contest_group(mode);
}

/* word @k of @s into @out */
static void word_k(const char *s, int k, char *out, int size)
{
    int i = 0, n = 0;

    out[0] = 0;
    while (s[i]) {
        while (s[i] == ' ')
            i++;
        if (!s[i])
            break;
        n = 0;
        while (s[i] && s[i] != ' ') {
            if (!k && n < size - 1)
                out[n++] = s[i];
            i++;
        }
        if (!k--) {
            out[n] = 0;
            return;
        }
    }
}

/* contact @upto's outcome against those before it */
static int judge(int upto, const char *call, const char *band, const char *mode, const char *rcvd)
{
    char m[24], o[24];
    int dupe = 0, newm = 0, pts;

    for (int i = 0; i < upto; i++)
        if (!(fq[i].out & 3) && same(i, call, band, mode, rules.dupe_scope))
            dupe = 1;
    if (dupe)
        return 1;
    if (contest_exch_check(&fp, rcvd, 0) != CONTEST_EX_OK)
        return 2;
    pts = contest_group(mode) == CONTEST_CW ? rules.points_cw
          : contest_group(mode) == CONTEST_PHONE ? rules.points_phone : rules.points_data;
    if (rules.mult_field >= 0) {
        word_k(rcvd, rules.mult_field, m, sizeof m);
        newm = 1;
        for (int i = 0; i < upto && newm; i++) {
            word_k(fq[i].rcvd, rules.mult_field, o, sizeof o);
            if (!(fq[i].out & 3) && !strcmp(o, m) &&
                (rules.mult_scope == SBX_SCOPE_ONCE || !strcmp(fq[i].band, band)))
                newm = 0;
        }
    }
    return pts << 8 | newm << 2;
}

int sbx_contest_add(const sbx_contest_qso *q)
{
    struct contest_qso c;

    if (!q || !q->call || !q->mode)
        return -7;
    memset(&c, 0, sizeof c);
    copy(c.call, sizeof c.call, q->call);
    copy(c.mode, sizeof c.mode, q->mode);
    c.date = q->date;
    c.time = q->time;
    if (!contest_call_ok(q->call))
        return -1;
    if (contest_qso_ok(&c))
        return -2;
    if (fn >= N)
        return -5;
    copy(fq[fn].call, sizeof fq[fn].call, q->call);
    copy(fq[fn].band, sizeof fq[fn].band, pota_band(q->freq_hz));
    copy(fq[fn].mode, sizeof fq[fn].mode, q->mode);
    copy(fq[fn].sent, sizeof fq[fn].sent, q->sent);
    copy(fq[fn].rcvd, sizeof fq[fn].rcvd, q->rcvd);
    fq[fn].date = q->date;
    fq[fn].time = q->time;
    fq[fn].hz = q->freq_hz;
    fq[fn].out = judge(fn, fq[fn].call, fq[fn].band, fq[fn].mode, fq[fn].rcvd);
    return fq[fn++].out;
}

int sbx_contest_check(const char *call, uint32_t freq_hz, const char *mode, const char *rcvd)
{
    char c[14];
    int r;

    if (!call || !mode)
        return 0;
    contest_norm(call, c, sizeof c);
    r = judge(fn, c, pota_band(freq_hz), mode, rcvd ? rcvd : "");
    return (r & 1) | (rcvd ? r & 4 : 0);
}

int sbx_contest_remove(uint32_t i)
{
    if (i >= (uint32_t)fn)
        return 0;
    memmove(&fq[i], &fq[i + 1], (fn - 1 - i) * sizeof fq[0]);
    fn--;
    for (int k = 0; k < fn; k++)
        fq[k].out = judge(k, fq[k].call, fq[k].band, fq[k].mode, fq[k].rcvd);
    return 1;
}

int sbx_contest_outcome(uint32_t i)
{
    return i < (uint32_t)fn ? fq[i].out : -6;
}

int sbx_contest_merge_add(const sbx_contest_qso *q)
{
    return -1;                          /* not in the simulator */
}

uint32_t sbx_contest_merge_done(uint32_t *added, uint32_t *repeated, uint32_t *refused)
{
    if (added)
        *added = 0;
    if (repeated)
        *repeated = 0;
    if (refused)
        *refused = 0;
    return 0;
}

uint32_t sbx_contest_points(void)
{
    uint32_t p = 0;

    for (int i = 0; i < fn; i++)
        p += (uint32_t)(fq[i].out >> 8);
    return p;
}

uint32_t sbx_contest_mults(void)
{
    uint32_t m = 0;

    for (int i = 0; i < fn; i++)
        m += (fq[i].out & 4) != 0;
    return m;
}

uint32_t sbx_contest_score(void)
{
    return rules.mult_field >= 0 ? sbx_contest_points() * sbx_contest_mults() : sbx_contest_points();
}

uint32_t sbx_contest_rate(uint32_t n, uint32_t date, uint32_t time)
{
    return 0;
}

int sbx_fd_set(int transmitters, int class_letter, uint32_t max_mw, int natural)
{
    if (transmitters < 1 || transmitters > 99 || class_letter < 'A' || class_letter > 'F')
        return 0;
    fd_mult = max_mw <= 5000 && natural ? 5 : max_mw <= 100000 ? 2 : 1;
    format(fd_class, sizeof fd_class, "%d%c", transmitters, class_letter);
    fd_ok = 1;
    return 1;
}

uint32_t sbx_fd_power_mult(void)
{
    return (uint32_t)fd_mult;
}

uint32_t sbx_fd_class_text(char *out, uint32_t cap)
{
    if (!fd_ok || cap <= strlen(fd_class))
        return 0;
    strcpy(out, fd_class);
    return strlen(out);
}

int sbx_fd_bonus(int kind, uint32_t count)
{
    return kind >= 0 && kind <= 18 ? 0 : -1;
}

void sbx_fd_bonus_clear(void)
{
}

uint32_t sbx_fd_bonus_total(void)
{
    return 0;
}

uint32_t sbx_fd_score(void)
{
    return sbx_contest_points() * (uint32_t)fd_mult;
}

static uint32_t put_tag(char *out, uint32_t cap, uint32_t n, const char *tag, const char *v)
{
    char t[128];
    int k;

    if (!v || !v[0] || n == 0xFFFFFFFFu)
        return n;
    k = format(t, sizeof t, "%s: %s\r\n", tag, v);
    if (n + (uint32_t)k + 1 > cap)
        return 0xFFFFFFFFu;
    memcpy(out + n, t, (unsigned)k + 1);
    return n + (uint32_t)k;
}

uint32_t sbx_contest_cabrillo_header(const sbx_cabrillo_header *h, char *out, uint32_t cap)
{
    char sc[16];
    uint32_t n = 0;

    n = put_tag(out, cap, n, "START-OF-LOG", "3.0");
    n = put_tag(out, cap, n, "CONTEST", h->contest);
    n = put_tag(out, cap, n, "CALLSIGN", h->callsign);
    n = put_tag(out, cap, n, "LOCATION", h->location);
    n = put_tag(out, cap, n, "CREATED-BY", h->created_by);
    if (h->claimed_score >= 0) {
        format(sc, sizeof sc, "%d", (int)h->claimed_score);
        n = put_tag(out, cap, n, "CLAIMED-SCORE", sc);
    }
    return n == 0xFFFFFFFFu ? 0 : n;
}

uint32_t sbx_contest_cabrillo_qso(uint32_t i, const char *mycall, int with_tx, char *out, uint32_t cap)
{
    char t[128];
    int g, k;

    if (i >= (uint32_t)fn)
        return 0;
    g = contest_group(fq[i].mode);
    k = format(t, sizeof t, "QSO: %5u %s %04u-%02u-%02u %04u %13s %s %13s %s\r\n", (unsigned)(fq[i].hz / 1000),
               g == CONTEST_CW ? "CW" : g == CONTEST_PHONE ? "PH" : "DG", (unsigned)(fq[i].date / 10000),
               (unsigned)(fq[i].date / 100 % 100), (unsigned)(fq[i].date % 100), (unsigned)(fq[i].time / 100),
               mycall ? mycall : "", fq[i].sent, fq[i].call, fq[i].rcvd);
    if ((uint32_t)k + 1 > cap)
        return 0;
    memcpy(out, t, (unsigned)k + 1);
    return (uint32_t)k;
}

uint32_t sbx_contest_cabrillo_end(char *out, uint32_t cap)
{
    if (cap < 14)
        return 0;
    strcpy(out, "END-OF-LOG:\r\n");
    return 13;
}

/* ------------------------------------------------ the log in lent memory
 *
 * The page uses the library's log in memory it lends (sbx_contest_work_*
 * and the *_in functions). The stand-in keeps its one log as above; an
 * area made by sbx_contest_work_init stands for it (a mark in its first
 * bytes, taken off by done), so the calls behave as the library's: a NULL
 * or unmade area is refused. */
#define WORK_MARK 0x57544E43u           /* "CNTW" */
#define WORK_SIZE 64u

static int made(void *work)
{
    uint32_t m;

    if (!work)
        return 0;
    memcpy(&m, work, sizeof m);
    return m == WORK_MARK;
}

uint32_t sbx_contest_work_size(void)
{
    return WORK_SIZE;
}

int sbx_contest_work_init(void *mem, uint32_t len)
{
    uint32_t m = WORK_MARK;

    if (!mem)
        return -1;
    if (len < WORK_SIZE)
        return -2;
    memcpy(mem, &m, sizeof m);
    sbx_contest_field_day();            /* Field Day, empty, 1B at 5 W natural, no bonuses */
    sbx_fd_set(1, 'B', 5000, 1);
    return 0;
}

void sbx_contest_work_done(void *work)
{
    if (made(work))
        memset(work, 0, sizeof(uint32_t));
}

void sbx_contest_field_day_in(void *work)
{
    if (made(work))
        sbx_contest_field_day();
}

int sbx_contest_define_in(void *work, const sbx_contest_rules *r)
{
    return made(work) ? sbx_contest_define(r) : SBX_CONTEST_BAD_WORK;
}

void sbx_contest_clear_in(void *work)
{
    if (made(work))
        sbx_contest_clear();
}

uint32_t sbx_contest_count_in(void *work)
{
    return made(work) ? sbx_contest_count() : 0;
}

int sbx_contest_add_in(void *work, const sbx_contest_qso *q)
{
    return made(work) ? sbx_contest_add(q) : SBX_CONTEST_BAD_WORK;
}

int sbx_contest_check_in(void *work, const char *call, uint32_t freq_hz, const char *mode, const char *rcvd)
{
    return made(work) ? sbx_contest_check(call, freq_hz, mode, rcvd) : SBX_CONTEST_BAD_WORK;
}

int sbx_contest_remove_in(void *work, uint32_t i)
{
    return made(work) ? sbx_contest_remove(i) : SBX_CONTEST_BAD_WORK;
}

int sbx_contest_outcome_in(void *work, uint32_t i)
{
    return made(work) ? sbx_contest_outcome(i) : SBX_CONTEST_BAD_WORK;
}

int sbx_contest_merge_add_in(void *work, const sbx_contest_qso *q)
{
    return made(work) ? sbx_contest_merge_add(q) : SBX_CONTEST_BAD_WORK;
}

uint32_t sbx_contest_merge_done_in(void *work, uint32_t *added, uint32_t *repeated, uint32_t *refused)
{
    return made(work) ? sbx_contest_merge_done(added, repeated, refused) : 0;
}

uint32_t sbx_contest_points_in(void *work)
{
    return made(work) ? sbx_contest_points() : 0;
}

uint32_t sbx_contest_mults_in(void *work)
{
    return made(work) ? sbx_contest_mults() : 0;
}

uint32_t sbx_contest_score_in(void *work)
{
    return made(work) ? sbx_contest_score() : 0;
}

uint32_t sbx_contest_rate_in(void *work, uint32_t n, uint32_t date, uint32_t time)
{
    return made(work) ? sbx_contest_rate(n, date, time) : 0;
}

int sbx_fd_set_in(void *work, int transmitters, int class_letter, uint32_t max_mw, int natural)
{
    return made(work) ? sbx_fd_set(transmitters, class_letter, max_mw, natural) : SBX_CONTEST_BAD_WORK;
}

uint32_t sbx_fd_power_mult_in(void *work)
{
    return made(work) ? sbx_fd_power_mult() : 0;
}

uint32_t sbx_fd_class_text_in(void *work, char *out, uint32_t cap)
{
    return made(work) ? sbx_fd_class_text(out, cap) : 0;
}

int sbx_fd_bonus_in(void *work, int kind, uint32_t count)
{
    return made(work) ? sbx_fd_bonus(kind, count) : SBX_CONTEST_BAD_WORK;
}

void sbx_fd_bonus_clear_in(void *work)
{
    if (made(work))
        sbx_fd_bonus_clear();
}

uint32_t sbx_fd_bonus_total_in(void *work)
{
    return made(work) ? sbx_fd_bonus_total() : 0;
}

uint32_t sbx_fd_score_in(void *work)
{
    return made(work) ? sbx_fd_score() : 0;
}

uint32_t sbx_contest_cabrillo_qso_in(void *work, uint32_t i, const char *mycall, int with_tx, char *out, uint32_t cap)
{
    return made(work) ? sbx_contest_cabrillo_qso(i, mycall, with_tx, out, cap) : 0;
}
