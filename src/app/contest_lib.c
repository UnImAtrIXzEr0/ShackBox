/* The page's log and the library's: see contest_lib.h */
#include "contest_lib.h"
#include "lib.h"
#include "shackbox_contest.h"

static void lib_qso(const struct contest_qso *q, sbx_contest_qso *x)
{
    memset(x, 0, sizeof *x);
    x->call = q->call;
    x->date = q->date;
    x->time = q->time;
    x->freq_hz = q->hz;
    x->mode = q->mode;
    x->sent = q->sent;
    x->rcvd = q->rcvd;
}

void contest_lib_power(const struct contest_book *b)
{
    int n, letter;

    if (b->set.preset == CONTEST_FD && contest_fd_class(b->set.my_exch, &n, &letter))
        sbx_fd_set(n, letter, contest_power_mw(b->set.power), contest_power_natural(b->set.power));
}

void contest_lib_load(const struct contest_book *b)
{
    const struct contest_preset *p = contest_preset(b->set.preset);

    if (b->set.preset == CONTEST_FD || !p)
        sbx_contest_field_day();
    else
        sbx_contest_define(&p->rules);
    contest_lib_power(b);
    for (int i = 0; i < b->n; i++)
        contest_lib_add(b, i);
}

int contest_lib_add(const struct contest_book *b, int i)
{
    sbx_contest_qso x;

    if (i < 0 || i >= b->n)
        return -7;
    lib_qso(&b->q[i], &x);
    return sbx_contest_add(&x);
}

uint32_t contest_lib_score(const struct contest_book *b)
{
    return b->set.preset == CONTEST_FD ? sbx_fd_score() : sbx_contest_score();
}

void contest_export_start(struct contest_export *x)
{
    x->stage = CONTEST_X_CABRILLO;
    x->i = 0;
    x->first = 1;
}

/* the Cabrillo header: the contest, our call, where we are, the score */
static int cabrillo_header(const struct contest_book *b, const char *my_call, char *out, int cap)
{
    const struct contest_preset *p = contest_preset(b->set.preset);
    sbx_cabrillo_header h;
    char loc[CONTEST_SENT_MAX + 1];
    const char *sp = strchr(b->set.my_exch, ' ');

    loc[0] = 0;
    if (b->set.preset == CONTEST_FD && sp)       /* Field Day: our section */
        format(loc, sizeof loc, "%s", sp + 1);
    else if (b->set.preset == CONTEST_STATE)     /* our state */
        format(loc, sizeof loc, "%s", b->set.my_exch);
    memset(&h, 0, sizeof h);
    h.contest = p ? p->rules.name : "";
    h.callsign = my_call;
    h.location = loc;
    h.created_by = "ShackBox";
    h.claimed_score = (int32_t)contest_lib_score(b);
    return (int)sbx_contest_cabrillo_header(&h, out, (uint32_t)cap);
}

int contest_export_next(struct contest_export *x, const struct contest_book *b, const char *my_call, char *out,
                        int cap, int *which, int *first)
{
    int n = 0, w;

    if (!my_call)
        my_call = "";
    *first = x->first;
    if (x->stage == CONTEST_X_CABRILLO) {
        *which = 0;
        if (x->first && !(n = cabrillo_header(b, my_call, out, cap)))
            return -1;
        for (; x->i < b->n; x->i++) {
            if (!(w = (int)sbx_contest_cabrillo_qso((uint32_t)x->i, my_call, 0, out + n, (uint32_t)(cap - n))))
                break;                  /* no room left in this part */
            n += w;
        }
        x->first = 0;
        if (x->i >= b->n && (w = (int)sbx_contest_cabrillo_end(out + n, (uint32_t)(cap - n))) > 0) {
            n += w;
            x->stage = CONTEST_X_ADIF;
            x->i = 0;
            x->first = 1;
        }
        return n ? n : -1;
    }
    if (x->stage == CONTEST_X_ADIF) {
        *which = 1;
        if (x->first && (n = contest_adif_header(out, cap)) < 0)
            return -1;
        for (; x->i < b->n; x->i++) {
            if ((w = contest_adif_record(out + n, cap - n, b, x->i, my_call)) < 0)
                break;
            n += w;
        }
        x->first = 0;
        if (x->i >= b->n)
            x->stage = CONTEST_X_DONE;
        return n ? n : -1;
    }
    return 0;
}
