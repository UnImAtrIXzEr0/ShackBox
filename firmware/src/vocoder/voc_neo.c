// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * The vocoders' speech coding by mbelib-neo (github.com/arancormonk/mbelib-neo, GPL-2.0-or-later), behind the
 * calls the modes and the voc task make (ambe.h, imbe.h). Built with VOCODER_BACKEND=neo (Makefile), in place of
 * ambe_dec.c, ambe_enc.c, imbe_dec.c and imbe_ana.c. This file is GPL-2.0-or-later as it only exists to link that
 * library; see docs/VOCODER_NEO.md for what that means for the image.
 *
 * Receiving: the frame as the modes hand it (DMR/YSF/NXDN AMBE+2 9 bytes MSB first, D-STAR 9 bytes as on the air,
 * IMBE 18 bytes c0..c7) is laid out in mbelib-neo's bit planes and decoded there, error correction included, so
 * that its repeat and mute rules see the errors as DVSI's decoder would.
 *
 * Sending: mbelib-neo's encoders give the parameter bits; DMR/YSF/NXDN and P25 frames are made by our frame layer
 * (ambe_frame.c, imbe_frame.c: bit-exact with MMDVMHost), D-STAR's by mbelib-neo's (its 3600x2400 frame and
 * DV data), as its own decoder reads them.
 *
 * mbelib-neo keeps an encoder's analysis in a context it allocates; there is one a rate here, made at the first
 * init and kept (an ambe_encoder lives in dv_area, a union the modes share, so it cannot own a pointer). Only one
 * mode sends at a time, so one context a rate is enough; ambe_enc_init() resets it. The decoders' state is all in
 * ambe_decoder / imbe_decoder. The library's few per-thread caches are plain statics in this build (-D__thread=):
 * the voc task is the only one that decodes, the sending mode's task the only one that encodes.
 */
#include <string.h>

#include "ambe.h"
#include "imbe.h"

/* ---- the frames in mbelib-neo's bit planes ---- */

/* DMR's AMBE+2 interleave (dsd's rW/rX/rY/rZ, as ambe_frame.c) */
static const uint8_t W[36] = {0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 2, 0, 2, 0, 2,
                              0, 2, 0, 2, 0, 2, 0, 2};
static const uint8_t X[36] = {23, 10, 22, 9, 21, 8, 20, 7, 19, 6, 18, 5, 17, 4, 16, 3, 15, 2, 14, 1, 13, 0, 12, 10,
                              11, 9, 10, 8, 9, 7, 8, 6, 7, 5, 6, 4};
static const uint8_t Y[36] = {0, 2, 0, 2, 0, 2, 0, 2, 0, 3, 0, 3, 1, 3, 1, 3, 1, 3, 1, 3, 1, 3, 1, 3, 1, 3, 1, 3,
                              1, 3, 1, 3, 1, 3, 1, 3};
static const uint8_t Z[36] = {5, 3, 4, 2, 3, 1, 2, 0, 1, 13, 0, 12, 22, 11, 21, 10, 20, 9, 19, 8, 18, 7, 17, 6,
                              16, 5, 15, 4, 14, 3, 13, 2, 12, 1, 11, 0};

static int bit_msb(const uint8_t *b, int i)
{
    return (b[i >> 3] >> (7 - (i & 7))) & 1;
}

static void dmr_planes(const uint8_t in9[9], char fr[4][24])
{
    memset(fr, 0, 4 * 24);
    for (int i = 0; i < 36; i++) {
        fr[W[i]][X[i]] = (char)bit_msb(in9, 2 * i);
        fr[Y[i]][Z[i]] = (char)bit_msb(in9, 2 * i + 1);
    }
}

/* IMBE: 18 bytes c0 (bit 22 first) .. c7 (bit 6 first) -> fr[c][bit] */
static const uint8_t CW_LEN[8] = {23, 23, 23, 23, 15, 15, 15, 7};

static void imbe_planes(const uint8_t in18[18], char fr[8][23])
{
    int k = 0;

    memset(fr, 0, 8 * 23);
    for (int c = 0; c < 8; c++)
        for (int j = 0; j < CW_LEN[c]; j++)
            fr[c][CW_LEN[c] - 1 - j] = (char)bit_msb(in18, k++);
}

/* the decoder's verdict as the voc task counts it: 'V' voice, 'R' repeat, 'E' erasure, 'T' tone, 'M' muted */
static int kind_of(int r, const mbe_process_result *res)
{
    if (r < 0)
        return 'M';
    if (res->flags & MBE_PROCESS_FLAG_MUTE)
        return 'M';
    if (res->flags & MBE_PROCESS_FLAG_ERASURE)
        return 'E';
    if (res->flags & MBE_PROCESS_FLAG_REPEAT)
        return 'R';
    if (res->flags & MBE_PROCESS_FLAG_TONE)
        return 'T';
    return 'V';
}

static void silence(int16_t *out)
{
    memset(out, 0, AMBE_N * sizeof *out);
}

/* ---- decoders ---- */

void ambe_dec_init(ambe_decoder *d)
{
    mbe_initMbeParms(&d->cur, &d->prev, &d->prev_enh);
}

int ambe_dec_frame(ambe_decoder *d, const uint8_t in9[9], int16_t out[AMBE_N])
{
    char fr[4][24], bits[49];
    mbe_process_result res;
    int r;

    dmr_planes(in9, fr);
    mbe_initProcessResult(&res);
    r = mbe_processAmbe3600x2450Frame(out, &res, (const char(*)[24])fr, bits, &d->cur, &d->prev, &d->prev_enh);
    if (r < 0)
        silence(out);
    return kind_of(r, &res);
}

int ambe_dec_frame_dstar(ambe_decoder *d, const uint8_t in9[9], int16_t out[AMBE_N])
{
    char fr[4][24], bits[49];
    mbe_process_result res;
    int r;

    mbe_initProcessResult(&res);
    if (mbe_decodeDStarDVData(in9, fr) < 0) {
        silence(out);
        return 'M';
    }
    r = mbe_processAmbe3600x2400Frame(out, &res, (const char(*)[24])fr, bits, &d->cur, &d->prev, &d->prev_enh);
    if (r < 0)
        silence(out);
    return kind_of(r, &res);
}

void imbe_dec_init(imbe_decoder *d)
{
    mbe_initMbeParms(&d->cur, &d->prev, &d->prev_enh);
}

int imbe_dec_frame(imbe_decoder *d, const uint8_t in18[18], int16_t out[IMBE_N])
{
    char fr[8][23], bits[88];
    mbe_process_result res;
    int r;

    imbe_planes(in18, fr);
    mbe_initProcessResult(&res);
    r = mbe_processImbe7200x4400Frame(out, &res, (const char(*)[23])fr, bits, &d->cur, &d->prev, &d->prev_enh);
    if (r < 0)
        silence(out);
    return kind_of(r, &res);
}

/* ---- encoders ---- */

static mbe_ambe2450_encoder *enc2450;
static mbe_ambe2400_encoder *enc2400;
static mbe_imbe4400_encoder *enc4400;

static mbe_parms enc_enh;       /* mbe_initMbeParms() wants a third set; the encoders keep none (not on the stack) */

static void enc_init(ambe_encoder *e, int dstar)
{
    e->dstar = dstar;
    if (dstar) {
        if (!enc2400)
            enc2400 = mbe_ambe2400EncoderAlloc();
        else
            mbe_ambe2400EncoderReset(enc2400);
        e->ok = enc2400 != 0;
    } else {
        if (!enc2450)
            enc2450 = mbe_ambe2450EncoderAlloc();
        else
            mbe_ambe2450EncoderReset(enc2450);
        e->ok = enc2450 != 0;
    }
    mbe_initMbeParms(&e->cur, &e->prev, &enc_enh);
}

void ambe_enc_init(ambe_encoder *e)
{
    enc_init(e, 0);
}

void ambe_enc_init_dstar(ambe_encoder *e)
{
    enc_init(e, 1);
}

int ambe_enc_frame(ambe_encoder *e, const int16_t in[AMBE_N], uint8_t out9[9])
{
    char bits[49];
    int r;

    if (!e->ok)
        return 0;
    if (e->dstar)
        r = mbe_encodeAmbe2400ParmsShort(enc2400, in, bits, &e->cur, &e->prev);
    else
        r = mbe_encodeAmbe2450ParmsShort(enc2450, in, bits, &e->cur, &e->prev);
    if (r < 0)
        return 0;
    mbe_moveMbeParms(&e->cur, &e->prev);
    if (e->dstar) {
        char fr[4][24];

        if (mbe_encodeAmbe3600x2400Frame(bits, fr) < 0 || mbe_encodeDStarDVData((const char(*)[24])fr, out9) < 0)
            return 0;
    } else {
        uint8_t d49[49];

        for (int i = 0; i < 49; i++)
            d49[i] = (uint8_t)(bits[i] & 1);
        ambe_encode_frame(d49, out9);
    }
    return 1;
}

/* the stepped form: the whole frame in ambe_enc_step() (mbelib-neo has no steps) */
static int16_t step_pcm[AMBE_N];
static int step_have;

int ambe_enc_put(ambe_encoder *e, const int16_t in[AMBE_N])
{
    (void)e;
    memcpy(step_pcm, in, sizeof step_pcm);
    step_have = 1;
    return 1;
}

int ambe_enc_step(ambe_encoder *e, uint8_t out9[9])
{
    if (!step_have)
        return -1;
    step_have = 0;
    return ambe_enc_frame(e, step_pcm, out9) ? 1 : -1;
}

void imbe_enc_init(imbe_encoder *e)
{
    if (!enc4400)
        enc4400 = mbe_imbe4400EncoderAlloc();
    else
        mbe_imbe4400EncoderReset(enc4400);
    e->ok = enc4400 != 0;
    mbe_initMbeParms(&e->cur, &e->prev, &enc_enh);
}

int imbe_enc_frame(imbe_encoder *e, const int16_t in[IMBE_N], uint8_t u88[88])
{
    char bits[88];

    if (!e->ok || mbe_encodeImbe4400ParmsShort(enc4400, in, bits, &e->cur, &e->prev) < 0)
        return 0;
    mbe_moveMbeParms(&e->cur, &e->prev);
    for (int i = 0; i < 88; i++)
        u88[i] = (uint8_t)(bits[i] & 1);
    return 1;
}

int imbe_enc_frame18(imbe_encoder *e, const int16_t in[IMBE_N], uint8_t out18[18])
{
    uint8_t u[88];

    if (!imbe_enc_frame(e, in, u))
        return 0;
    imbe_encode_frame(u, out18);
    return 1;
}
