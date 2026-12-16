/* The AUDIO page's numbers: see af_scope.h */
#include "af_scope.h"

/* 100 log10(p): log2 to 10 bits of fraction by squaring, x 30.103 */
int af_db10(uint64_t p)
{
    int top = 0;
    uint64_t m;
    uint32_t frac = 0;

    if (!p)
        return 0;
    while (top < 63 && p >> (top + 1))
        top++;
    /* the mantissa in [1, 2), Q30 */
    m = top >= 30 ? p >> (top - 30) : p << (30 - top);
    for (int b = 0; b < 10; b++) {
        m = m * m >> 30;
        frac <<= 1;
        if (m >= (2ull << 30)) {
            m >>= 1;
            frac |= 1;
        }
    }
    /* (top + frac / 1024) x 10 log10(2) x 10, rounded */
    return (int)(((int64_t)top * 1024 + frac) * 30103 / 1024 + 500) / 1000;
}

void af_level(const int16_t *x, int n, int *peak10, int *rms10)
{
    uint32_t peak = 0;
    uint64_t sum = 0;
    int fs = af_db10(32768ull * 32768);

    for (int i = 0; i < n; i++) {
        int32_t s = x[i];
        uint32_t a = (uint32_t)(s < 0 ? -s : s);

        if (a > peak)
            peak = a;
        sum += (uint64_t)((int64_t)s * s);
    }
    if (!peak || n <= 0) {
        *peak10 = *rms10 = AF_SILENT;
        return;
    }
    *peak10 = af_db10((uint64_t)peak * peak) - fs;
    *rms10 = sum / (uint32_t)n ? af_db10(sum / (uint32_t)n) - fs : AF_SILENT;
}

void af_columns(const int16_t *db10, int bins, int cols, int16_t *out)
{
    for (int c = 0; c < cols; c++) {
        int a = c * bins / cols, b = (c + 1) * bins / cols, top = db10[a];

        for (int k = a + 1; k < b; k++)
            if (db10[k] > top)
                top = db10[k];
        out[c] = (int16_t)(top - AF_SPEC_FS);
    }
}

int af_row(int dbfs10, int ref10, int range10, int h)
{
    int below = ref10 - dbfs10, r;

    if (below <= 0)
        return 0;
    if (below >= range10)
        return h - 1;
    r = below * (h - 1) / range10;
    return r;
}

int af_trigger(const int16_t *x, int n, int need, int th)
{
    for (int i = n - need; i >= 1; i--) {
        if (x[i - 1] >= 0 || x[i] < 0)
            continue;
        for (int k = i - 1; k >= 0 && k >= i - 32; k--)
            if (x[k] < -th)
                return i;
    }
    return n - need < 0 ? 0 : n - need;
}
