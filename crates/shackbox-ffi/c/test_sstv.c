/* Host check of the SSTV C interface the way the ShackBox firmware would call
 * it: sizes and times of every mode, the receive mask (only Martin at start),
 * then a PD120 picture (640 x 496, two lines a call) sent by the library and
 * read back through the same interface with PD120 enabled.
 *   make -C crates/shackbox-ffi/c test_sstv && ./test_sstv */
#include <stdio.h>
#include <stdlib.h>
#include "shackbox_sstv.h"

static int starts, start_mode, lines, bad, ends, next_y, lost;

static void on_start(int mode) { starts++; start_mode = mode; }
static void on_line(int y, const uint8_t *rgb)
{
    /* Green follows the line (0..495 scaled to 0..247), red the column. */
    int g = rgb[3 * 320 + 1], r = rgb[3 * 320];
    if (y != next_y || abs(g - y / 2) > 10 || abs(r - 320 * 255 / 639) > 10) bad++;
    next_y = y + 1;
    lines++;
}
static void on_end(int l) { ends++; lost = l; }
static void picture(int y, uint8_t *rgb)
{
    for (int x = 0; x < 640; x++) {
        rgb[3 * x] = (uint8_t)(x * 255 / 639);
        rgb[3 * x + 1] = (uint8_t)(y / 2);
        rgb[3 * x + 2] = 100;
    }
}

static void send(int mode)
{
    static int16_t buf[1000];
    static const int16_t tail[600];
    if (!sbx_sstv_tx_start(mode, 12000, picture)) { printf("FAIL start\n"); exit(1); }
    uint32_t n;
    while ((n = sbx_sstv_tx_read(buf, 1000)) > 0) sbx_sstv_rx_push(buf, n);
    sbx_sstv_rx_push(tail, 600);
}

int main(void)
{
    int fail = 0;
    for (int m = 1; m <= 10; m++)
        if (sbx_sstv_seconds(m) < 30 || sbx_sstv_width(m) < 320 || sbx_sstv_height(m) < 240) fail++;
    if (sbx_sstv_width(9) != 640 || sbx_sstv_height(9) != 496 || sbx_sstv_width(11) != 0) fail++;
    sbx_sstv_rx_set(on_start, on_line, on_end);
    sbx_sstv_rx_reset();
    send(9);
    if (starts != 0) { printf("FAIL: PD120 started with only Martin enabled\n"); fail++; }
    if (sbx_sstv_rx_modes(1u << 8 | 3u) != (1u << 8 | 3u)) fail++;
    send(9);
    printf("PD120: starts %d (mode %d), lines %d, bad %d, ends %d lost %d\n", starts, start_mode, lines, bad, ends, lost);
    if (starts != 1 || start_mode != 9 || lines != 496 || bad != 0 || ends != 1 || lost) fail++;
    printf("%s\n", fail ? "FAIL" : "ok");
    return fail ? 1 : 0;
}
