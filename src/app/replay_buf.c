/* Instant replay's store: see replay_buf.h.
 *
 * IMA ADPCM as the IMA Digital Audio Focus and Technical Working Group's
 * "Recommended Practices for Enhancing Digital Audio Compatibility in
 * Multimedia Systems" (rev. 3.00, 1992) describes it, and its block in a
 * WAVE file as Microsoft's "Multimedia Standards Update" (rev. 3.0, 1994,
 * WAVE_FORMAT_IMA_ADPCM) lays it out (docs/PROVENANCE.md). Written here
 * from those descriptions. */
#include "lib.h"
#include "replay_buf.h"

#define barrier() __asm__ volatile("" ::: "memory")

/* the step sizes (the IMA's table: 89 steps, each about 1.1 times the last) */
static const int16_t step_size[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
};

/* how the index moves for a code's magnitude (its low three bits) */
static const int8_t index_step[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

static int clamp16(int v)
{
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}

static int clamp_index(int i)
{
    return i < 0 ? 0 : i > 88 ? 88 : i;
}

/* the difference @code stands for at @step: the decoder's, so the encoder
 * predicts as the decoder will */
static int difference(int code, int step)
{
    int d = step >> 3;

    if (code & 4)
        d += step;
    if (code & 2)
        d += step >> 1;
    if (code & 1)
        d += step >> 2;
    return code & 8 ? -d : d;
}

int replay_adpcm_encode(struct replay_adpcm *st, int s)
{
    int step = step_size[st->index], diff = s - st->pred, code = 0;

    if (diff < 0) {
        code = 8;
        diff = -diff;
    }
    if (diff >= step) {
        code |= 4;
        diff -= step;
    }
    if (diff >= step >> 1) {
        code |= 2;
        diff -= step >> 1;
    }
    if (diff >= step >> 2)
        code |= 1;
    st->pred = clamp16(st->pred + difference(code, step));
    st->index = clamp_index(st->index + index_step[code & 7]);
    return code;
}

int replay_adpcm_decode(struct replay_adpcm *st, int code)
{
    st->pred = clamp16(st->pred + difference(code & 15, step_size[st->index]));
    st->index = clamp_index(st->index + index_step[code & 7]);
    return st->pred;
}

int replay_block_encode(const int16_t *in, int n, int index, uint8_t *out)
{
    struct replay_adpcm st;

    memset(out, 0, REPLAY_BLOCK);
    if (n <= 0)
        return clamp_index(index);
    if (n > REPLAY_BLOCK_SAMPLES)
        n = REPLAY_BLOCK_SAMPLES;
    st.pred = in[0];
    st.index = clamp_index(index);
    out[0] = (uint8_t)in[0];
    out[1] = (uint8_t)((uint16_t)in[0] >> 8);
    out[2] = (uint8_t)st.index;
    for (int i = 1; i < n; i++) {
        int code = replay_adpcm_encode(&st, in[i]);

        out[4 + (i - 1) / 2] |= (uint8_t)(i & 1 ? code : code << 4);
    }
    return st.index;
}

int replay_block_decode(const uint8_t *in, int16_t *out)
{
    struct replay_adpcm st;

    if (in[2] > 88 || in[3])
        return -1;
    st.pred = (int16_t)(in[0] | in[1] << 8);
    st.index = in[2];
    out[0] = (int16_t)st.pred;
    for (int i = 1; i < REPLAY_BLOCK_SAMPLES; i++) {
        uint8_t b = in[4 + (i - 1) / 2];

        out[i] = (int16_t)replay_adpcm_decode(&st, i & 1 ? b & 15 : b >> 4);
    }
    return 0;
}

/* ---------------------------------------------------------- the rates */

/* 16 kHz to 8 kHz: a 48-tap low-pass, windowed sinc at 3.4 kHz
 * (Blackman), scaled to sum to 1 (Q15: 32768) */
static const int16_t dec_taps[REPLAY_DEC_TAPS] = {
    0, -1, -1, 6, 12, -11, -41, -2, 89, 64, -132, -202, 112, 422, 65, -666,
    -506, 795, 1322, -542, -2721, -777, 6211, 12888, 12888, 6211, -777, -2721,
    -542, 1322, 795, -506, -666, 65, 422, 112, -202, -132, 64, 89, -2, -41, -11,
    12, 6, -1, -1, 0,
};

int replay_dec_put(struct replay_dec *d, int16_t s, int16_t *out)
{
    int32_t y = 0;
    int k = d->at;

    d->x[k] = s;
    d->at = k + 1 == REPLAY_DEC_TAPS ? 0 : k + 1;
    d->odd = !d->odd;
    if (d->odd)
        return 0;
    /* the oldest input (at the next write) with the first tap */
    k = d->at;
    for (int i = 0; i < REPLAY_DEC_TAPS; i++) {
        y += (int32_t)d->x[k] * dec_taps[i];
        k = k + 1 == REPLAY_DEC_TAPS ? 0 : k + 1;
    }
    *out = (int16_t)clamp16((y + 16384) >> 15);
    return 1;
}

/* 8 kHz to 48 kHz: vocoder/voc_up6.c's design (a 72-tap windowed sinc,
 * cut-off 3.6 kHz of the input's 4, Blackman; h[p][i] the prototype's tap
 * p + 6 i), each phase scaled to sum to 1 (Q15), so a steady level stays */
static const int16_t up_taps[REPLAY_UP][REPLAY_UP_TAPS] = {
    { 0, 57, -357, 1160, -2677, 5393, 29199, 659, -1142, 676, -238, 38 },
    { -1, 65, -418, 1502, -4037, 11110, 26904, -2661, 198, 200, -112, 18 },
    { 0, 46, -367, 1533, -4770, 17138, 22669, -4426, 1116, -163, -13, 5 },
    { 5, -13, -163, 1116, -4426, 22669, 17138, -4770, 1533, -367, 46, 0 },
    { 18, -112, 200, 198, -2661, 26904, 11110, -4037, 1502, -418, 65, -1 },
    { 38, -238, 676, -1142, 659, 29199, 5393, -2677, 1160, -357, 57, 0 },
};

void replay_up6(struct replay_up *u, const int16_t *in, int n, int16_t *out)
{
    for (int j = 0; j < n; j++) {
        memmove(&u->x[1], &u->x[0], (REPLAY_UP_TAPS - 1) * sizeof u->x[0]);
        u->x[0] = in[j];
        for (int p = 0; p < REPLAY_UP; p++) {
            int32_t y = 0;

            for (int i = 0; i < REPLAY_UP_TAPS; i++)
                y += (int32_t)u->x[i] * up_taps[p][i];
            *out++ = (int16_t)clamp16((y + 16384) >> 15);
        }
    }
}

/* ---------------------------------------------------------- the ring */

uint32_t replay_ring_blocks(uint32_t seconds)
{
    return (seconds * REPLAY_RATE + REPLAY_BLOCK_SAMPLES - 1) / REPLAY_BLOCK_SAMPLES;
}

uint32_t replay_ring_bytes(uint32_t seconds)
{
    uint32_t n = replay_ring_blocks(seconds) + REPLAY_GUARD + 1;

    return n * (REPLAY_BLOCK + (uint32_t)sizeof(uint32_t));
}

void replay_ring_init(struct replay_ring *r, void *mem, uint32_t seconds)
{
    memset(r, 0, sizeof *r);
    r->keep = replay_ring_blocks(seconds);
    r->n = r->keep + REPLAY_GUARD + 1;
    r->seq = (volatile uint32_t *)mem;  /* first: 4-aligned as @mem is */
    r->blocks = (uint8_t *)mem + r->n * sizeof(uint32_t);
    for (uint32_t i = 0; i < r->n; i++)
        r->seq[i] = 0;
}

void replay_ring_put8k(struct replay_ring *r, int16_t s)
{
    uint32_t slot = r->done % r->n;
    uint8_t *b = r->blocks + slot * REPLAY_BLOCK;
    uint32_t i = r->fill;

    if (i == 0) {                       /* a new block: the slot no longer the old one */
        r->seq[slot] = 0;
        barrier();
        memset(b, 0, REPLAY_BLOCK);
        r->st.pred = s;
        b[0] = (uint8_t)s;
        b[1] = (uint8_t)((uint16_t)s >> 8);
        b[2] = (uint8_t)r->st.index;
    } else {
        int code = replay_adpcm_encode(&r->st, s);

        b[4 + (i - 1) / 2] |= (uint8_t)(i & 1 ? code : code << 4);
    }
    if (++i < REPLAY_BLOCK_SAMPLES) {
        r->fill = i;
        return;
    }
    r->fill = 0;
    barrier();                          /* the block whole before its number */
    r->seq[slot] = r->done + 1;
    barrier();
    r->done = r->done + 1;
}

void replay_ring_put(struct replay_ring *r, int16_t s)
{
    int16_t y;

    if (replay_dec_put(&r->dec, s, &y))
        replay_ring_put8k(r, y);
}

uint32_t replay_ring_snap(const struct replay_ring *r, uint32_t *first, uint32_t *last)
{
    uint32_t done = r->done, n = done < r->keep ? done : r->keep;

    *last = done;
    *first = done - n + 1;
    return n;
}

int replay_ring_read(const struct replay_ring *r, uint32_t no, int16_t *out)
{
    uint8_t copy[REPLAY_BLOCK];
    uint32_t slot;

    if (!no || no > r->done || r->done - no >= r->n - 1)
        return -1;                      /* not yet, or its slot written again */
    slot = (no - 1) % r->n;
    if (r->seq[slot] != no)
        return -1;
    barrier();
    memcpy(copy, r->blocks + slot * REPLAY_BLOCK, REPLAY_BLOCK);
    barrier();
    if (r->seq[slot] != no)             /* the writer came by meanwhile */
        return -1;
    return replay_block_decode(copy, out);
}
