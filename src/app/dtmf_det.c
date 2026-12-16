/* A DTMF receiver: see dtmf_det.h */
#include "dtmf_det.h"

/* 2 cos(2 pi f / 8000), Q14, for 697 770 852 941 1209 1336 1477 1633 Hz */
static const int32_t coef[8] = { 27980, 26956, 25701, 24219, 19073, 16325, 13085, 9315 };
static const char keys[4][5] = { "123A", "456B", "789C", "*0#D" };

static void bank_reset(struct dtmf_goertzel *g, int skip)
{
    for (int k = 0; k < 8; k++)
        g->s1[k] = g->s2[k] = 0;
    g->energy = 0;
    g->n = -skip;
}

void dtmf_det_init(struct dtmf_det *d)
{
    bank_reset(&d->g[0], 0);
    bank_reset(&d->g[1], DTMF_DET_N / 2);
    d->cand = d->cand_n = d->down = d->off_n = d->last = 0;
}

int dtmf_det_block(const int64_t pw[8], int64_t energy, int n)
{
    int r = 0, c = 4;

    if (n <= 0 || energy < (int64_t)DTMF_DET_MIN_MS * n)
        return 0;                       /* too quiet */
    for (int i = 1; i < 4; i++)
        if (pw[i] > pw[r])
            r = i;
    for (int i = 5; i < 8; i++)
        if (pw[i] > pw[c])
            c = i;
    for (int i = 0; i < 8; i++)         /* the others of each group 6 dB under */
        if (i != r && i != c && pw[i] * 4 > pw[i < 4 ? r : c])
            return 0;
    if (pw[c] * 10 > pw[r] * 63)        /* the column tone more than 8 dB over the row's */
        return 0;
    if (pw[r] > pw[c] * 4)              /* the row tone more than 6 dB over the column's */
        return 0;
    /* a pure pair gives pw[r] + pw[c] = n * energy / 2: at least 60 % of
     * that (two more tones as loud leave 50 %; 1 % mistuned, 72 %) */
    if ((pw[r] + pw[c]) * 10 < energy * n * 3)
        return 0;
    return keys[r][c - 4];
}

/* a block's verdict into the digit timing: the digit when it is new */
static int step(struct dtmf_det *d, int got, int quiet)
{
    d->last = got;
    if (got && got == d->cand) {
        d->cand_n++;
    } else {
        d->cand = got;
        d->cand_n = got ? 1 : 0;
    }
    if (d->down) {
        if (got == d->down)
            d->off_n = 0;
        else if (quiet || ++d->off_n >= DTMF_DET_OFF)
            d->down = 0;
    }
    if (d->cand && d->cand_n >= DTMF_DET_ON && d->cand != d->down) {
        d->down = d->cand;
        d->off_n = 0;
        return d->down;
    }
    return 0;
}

int dtmf_det_put(struct dtmf_det *d, int16_t x)
{
    int got = -1, quiet = 0;

    for (int b = 0; b < 2; b++) {
        struct dtmf_goertzel *g = &d->g[b];

        if (g->n < 0) {
            g->n++;
            continue;
        }
        for (int k = 0; k < 8; k++) {
            int32_t s0 = x + (int32_t)(((int64_t)coef[k] * g->s1[k]) >> 14) - g->s2[k];

            g->s2[k] = g->s1[k];
            g->s1[k] = s0;
        }
        g->energy += (int32_t)x * x;
        if (++g->n == DTMF_DET_N) {
            int64_t pw[8];

            for (int k = 0; k < 8; k++) {
                int64_t s1 = g->s1[k], s2 = g->s2[k];

                pw[k] = s1 * s1 + s2 * s2 - ((coef[k] * s1) >> 14) * s2;
            }
            got = dtmf_det_block(pw, g->energy, DTMF_DET_N);
            quiet = g->energy < (int64_t)DTMF_DET_MIN_MS * DTMF_DET_N;
            bank_reset(g, 0);
        }
    }
    return got < 0 ? 0 : step(d, got, quiet);
}
