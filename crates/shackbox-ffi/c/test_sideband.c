/* Host check of the DSB/ISB C interface the way the firmware would call
 * it: memory from malloc, refused settings, an ISB modulator feeding an
 * ISB receiver (upper tone right, lower tone left, the other side quiet),
 * and a DSB signal with a 9 Hz carrier error demodulated with the loop.
 *   make -C crates/shackbox-ffi/c test_sideband && ./test_sideband */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "shackbox_sideband.h"

#define RATE 12000
#define N (RATE * 2)
#define PI 3.14159265358979323846

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* Power of a tone at f in x[0..n) (stride s), Hann window, relative to
 * full scale squared. */
static double tone(const int16_t *x, int n, int s, double f)
{
    double re = 0, im = 0, ws = 0;
    for (int k = 0; k < n; k++) {
        double w = 0.5 - 0.5 * cos(2 * PI * k / n), v = x[k * s] / 32768.0;
        re += w * v * cos(2 * PI * f * k / RATE);
        im -= w * v * sin(2 * PI * f * k / RATE);
        ws += w;
    }
    return 4 * (re * re + im * im) / (ws * ws);
}

int main(void)
{
    uint32_t nr = sbx_sideband_rx_bytes(), nt = sbx_sideband_tx_bytes();
    printf("rx %u bytes, tx %u bytes\n", (unsigned)nr, (unsigned)nt);
    void *rx = malloc(nr), *tx = malloc(nt), *dr = malloc(nr), *dt = malloc(nt);
    int16_t *u = malloc(N * 2), *l = malloc(N * 2), *iq = malloc(N * 4), *st = malloc(N * 4);
    if (!rx || !tx || !dr || !dt || !u || !l || !iq || !st) return 1;

    CHECK(sbx_isb_rx_init(rx, nr, 8000) == 0);
    CHECK(sbx_isb_rx_process(rx, iq, 1, st) == -1);
    CHECK(sbx_isb_rx_init(rx, nr - 1, RATE) == 0);
    CHECK(sbx_isb_rx_init(rx, nr, RATE) == 1);
    CHECK(sbx_isb_tx_init(tx, nt, RATE) == 1);
    CHECK(sbx_sideband_rx_set_band(rx, 300, 2700) == 1);
    CHECK(sbx_sideband_rx_set_band(rx, 2000, 2100) == 0);
    CHECK(sbx_dsb_rx_set_costas(rx, 1) == 0);      /* not a DSB receiver */
    CHECK(sbx_dsb_tx_process(tx, u, 10, iq) == -1); /* an ISB modulator */

    for (int k = 0; k < N; k++) {
        u[k] = (int16_t)(20000 * sin(2 * PI * 900 * k / RATE));
        l[k] = (int16_t)(20000 * sin(2 * PI * 1600 * k / RATE));
    }
    CHECK(sbx_isb_tx_process(tx, u, l, N, iq) == N);
    CHECK(sbx_isb_rx_process(rx, iq, N, st) == N);
    int h = N / 2; /* second half, after the filters fill */
    double ul = tone(st + 2 * h, h, 2, 900), ur = tone(st + 2 * h + 1, h, 2, 900);
    double ll = tone(st + 2 * h, h, 2, 1600), lr = tone(st + 2 * h + 1, h, 2, 1600);
    printf("ISB: upper tone right %.1f dB, left %.1f dB; lower tone left %.1f dB, right %.1f dB\n",
           10 * log10(ur), 10 * log10(ul + 1e-30), 10 * log10(ll), 10 * log10(lr + 1e-30));
    CHECK(10 * log10(ur / (ul + 1e-30)) > 60);
    CHECK(10 * log10(ll / (lr + 1e-30)) > 60);

    /* DSB: the modulator's I/Q turned by a 9 Hz carrier error. */
    CHECK(sbx_dsb_tx_init(dt, nt, RATE) == 1);
    CHECK(sbx_dsb_rx_init(dr, nr, RATE) == 1);
    CHECK(sbx_dsb_tx_process(dt, u, N, iq) == N);
    for (int k = 0; k < N; k++) {
        double p = 2 * PI * 9.0 * k / RATE + 0.7, i = iq[2 * k], q = iq[2 * k + 1];
        iq[2 * k] = (int16_t)(i * cos(p) - q * sin(p));
        iq[2 * k + 1] = (int16_t)(i * sin(p) + q * cos(p));
    }
    CHECK(sbx_dsb_rx_process(dr, iq, N, st) == N);
    int off = sbx_dsb_rx_offset_mhz(dr), lock = sbx_dsb_rx_lock_pct(dr);
    double a = tone(st + h, h, 1, 900);
    printf("DSB: offset %d mHz, lock %d %%, tone %.2f dB (sent %.2f dB)\n", off, lock,
           10 * log10(a), 10 * log10(tone(u + h, h, 1, 900)));
    CHECK(abs(off - 9000) < 300);
    CHECK(lock > 90);
    CHECK(fabs(10 * log10(a / tone(u + h, h, 1, 900))) < 0.3);

    free(rx); free(tx); free(dr); free(dt); free(u); free(l); free(iq); free(st);
    printf(fails ? "test_sideband: %d FAILED\n" : "test_sideband: ok\n", fails);
    return fails != 0;
}
