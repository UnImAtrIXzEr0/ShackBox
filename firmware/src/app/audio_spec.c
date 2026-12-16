/* The receive audio's spectrum: see audio_spec.h */
#include "audio_spec.h"
#include "audio_spec_tab.h"

#define N AUDIO_SPEC_N
#define LOG2_N 9

/* 10 x 10 log10(p): log2 from the top bit and the four under it */
static int16_t db10_of(uint64_t p)
{
    int top = 0, frac;

    if (p < 2)
        return 0;
    while (p >> (top + 1))
        top++;
    frac = top >= 4 ? (int)(p >> (top - 4)) & 15 : (int)(p << (4 - top)) & 15;
    /* 10 log10(2) = 3.0103 dB a power of two; the fraction linear inside it */
    return (int16_t)((top * 16 + frac) * 30103 / 16000);
}

void audio_spec(const int16_t *x, int16_t *db10, int bins)
{
    int32_t re[N], im[N];

    for (int i = 0; i < N; i++) {       /* windowed, in bit-reversed order */
        int j = 0;

        for (int b = 0; b < LOG2_N; b++)
            j |= ((i >> b) & 1) << (LOG2_N - 1 - b);
        re[j] = (int32_t)x[i] * hann[i] >> 15;
        im[j] = 0;
    }
    for (int len = 2; len <= N; len <<= 1) {    /* each stage halved: no overflow */
        int step = N / len;

        for (int i = 0; i < N; i += len)
            for (int k = 0; k < len / 2; k++) {
                int a = i + k, b = a + len / 2;
                int64_t c = tw_cos[k * step], s = tw_sin[k * step];
                int32_t tr = (int32_t)((re[b] * c + im[b] * s) >> 15);
                int32_t ti = (int32_t)((im[b] * c - re[b] * s) >> 15);

                re[b] = (re[a] - tr) >> 1;
                im[b] = (im[a] - ti) >> 1;
                re[a] = (re[a] + tr) >> 1;
                im[a] = (im[a] + ti) >> 1;
            }
    }
    if (bins > N / 2)
        bins = N / 2;
    for (int k = 0; k < bins; k++)
        db10[k] = db10_of((uint64_t)((int64_t)re[k] * re[k]) + (uint64_t)((int64_t)im[k] * im[k]));
}
