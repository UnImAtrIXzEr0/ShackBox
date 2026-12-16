/* Host check of the VARA monitor's C interface the way the ShackBox firmware
 * would call it: claim the shared work area, push 12 kHz audio, run the
 * work function, read events and status, and the seeds buffer.
 *
 * The audio here is made in C: noise, then 5.3 s of a tone hopping over the
 * 500 Hz band at the level-1 rate (23.4 baud), then noise. That is not a
 * VARA frame (frames are made and decoded in the Rust tests, from the
 * crate's own tables); it checks the detect-only path: one burst reported,
 * guessed as a level-1 frame, nothing decoded, no seeds.
 *   make -C crates/shackbox-ffi/c test */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "shackbox_rxmode.h"
#include "shackbox_vara_rx.h"

#define RATE 12000
#define SYMBOL 512                      /* level 1: 23.4 baud at 12 kHz */

static uint32_t rnd = 12345u;
static int noise(void)
{
    rnd = rnd * 1103515245u + 12345u;
    return (int)((rnd >> 16) % 801) - 400;
}

int main(void)
{
    /* The structs are as the Rust side lays them out. */
    if (sizeof(struct sbx_vara_event) != 128 || offsetof(struct sbx_vara_event, at_ms) != 12 ||
        offsetof(struct sbx_vara_event, bytes) != 28 || offsetof(struct sbx_vara_event, text) != 80)
        return 1;
    if (sizeof(struct sbx_vara_status) != 36 || offsetof(struct sbx_vara_status, seconds) != 32)
        return 2;

    struct sbx_vara_event ev;
    struct sbx_vara_status st;
    uint8_t buf[64];

    /* Nothing without the work area. */
    for (int m = SBX_RXMODE_FT8; m <= SBX_RXMODE_VARA; m++)
        sbx_rxmode_release(m);
    if (sbx_vara_rx_start() != -1 || sbx_vara_rx_work(10) != -1 || sbx_vara_rx_next_event(&ev) != -1)
        return 3;
    if (sbx_rxmode_claim(SBX_RXMODE_VARA) != 0 || sbx_vara_rx_start() != 0)
        return 4;
    if (sbx_rxmode_bytes() < 230000)
        return 5;

    /* Seeds: none yet; damaged bytes refused. */
    if (sbx_vara_rx_seeds_save(buf, sizeof buf) != 0 || sbx_vara_rx_seeds_save(buf, 4) != -1)
        return 6;
    for (size_t i = 0; i < sizeof buf; i++)
        buf[i] = (uint8_t)i;
    if (sbx_vara_rx_seeds_load(buf, sizeof buf) != -1 || sbx_vara_rx_seeds_load(NULL, 18) != -1)
        return 7;

    /* 2 s of noise, a 5.3 s hopping tone, 2 s of noise. */
    size_t n = (size_t)(2 * RATE) + 124 * SYMBOL + (size_t)(2 * RATE);
    int16_t *a = malloc(n * sizeof *a);
    if (!a)
        return 8;
    double phase = 0.0;
    uint32_t hop = 7u;
    for (size_t i = 0; i < n; i++) {
        int v = noise();
        size_t k = i - (size_t)(2 * RATE);
        if (i >= (size_t)(2 * RATE) && k < 124 * SYMBOL) {
            if (k % SYMBOL == 0)
                hop = hop * 1664525u + 1013904223u;
            double f = (54 + (hop >> 24) % 21) * (double)RATE / SYMBOL;   /* bins 54..74: 1266..1734 Hz */
            v += (int)(6000.0 * sin(phase));
            phase += 2.0 * M_PI * f / RATE;
        }
        a[i] = (int16_t)v;
    }
    for (size_t i = 0; i < n; i += 480) {
        size_t m = n - i < 480 ? n - i : 480;
        sbx_vara_rx_push(a + i, (uint32_t)m);
        sbx_vara_rx_work(64);
    }
    free(a);
    sbx_vara_rx_flush();
    int guard = 0;
    while (sbx_vara_rx_work(4096) == 1 && guard++ < 100000)
        ;

    int bursts = 0, frames = 0, seeds = 0;
    while (sbx_vara_rx_next_event(&ev) == 1) {
        if (ev.kind == SBX_VARA_EV_BURST) {
            bursts++;
            printf("burst at %.2f s, %.2f s, guess %d, %d tones\n", ev.at_ms / 1000.0, ev.dur_ms / 1000.0, ev.guess,
                   ev.tones);
            if (ev.guess != SBX_VARA_GUESS_LEVEL1 || ev.tones < 15 || ev.at_ms < 1800 || ev.at_ms > 2300)
                return 9;
        } else if (ev.kind == SBX_VARA_EV_FRAME) {
            frames++;
        } else if (ev.kind == SBX_VARA_EV_SEEDS) {
            seeds++;
        }
    }
    if (bursts != 1 || frames != 0 || seeds != 0)
        return 10;
    if (sbx_vara_rx_status(&st) != 0 || st.have_seeds || st.bursts != 1 || st.frames != 0 || st.seconds != 9)
        return 11;
    printf("status: kept %u, undecoded %u, search phase %u\n", st.kept, st.undecoded, st.phase);
    if (sbx_vara_rx_seeds_save(buf, sizeof buf) != 0)
        return 12;
    if (sbx_rxmode_release(SBX_RXMODE_VARA) != 0 || sbx_vara_rx_status(&st) != -1)
        return 13;
    puts("PASS");
    return 0;
}
