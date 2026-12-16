/* What the FT8 page (ft8_ui.c) shows, worked out without LVGL or the
 * RTOS (ft8_view.c), for the host tests. */
#ifndef FT8_VIEW_H
#define FT8_VIEW_H

#include <stdint.h>
#include "ft8_rx.h"

/* ---- the slot bar: even or odd, the 15 s and what the receiver does */
enum ft8_bar_colour {
    FT8_BAR_WAIT,                       /* waiting for a slot (or no time) */
    FT8_BAR_RX,                         /* listening */
    FT8_BAR_DECODE,                     /* the last slot being decoded */
    FT8_BAR_TX,                         /* transmitting (never while TX is locked) */
};

struct ft8_bar {
    int parity;                         /* 0 even (:00 :30), 1 odd (:15 :45); -1 no time */
    int fill;                           /* pixels of the bar's width gone, 0..width */
    int left_s;                         /* seconds to the slot's end, 1..15; 0 no time */
    int colour;                         /* FT8_BAR_* */
};

/* the bar @width pixels wide at UTC @utc_ms of the day (-1: no time), the
 * receiver in @rx_state (enum ft8_rx_state), @on_air transmitting */
void ft8_bar(int32_t utc_ms, int rx_state, int on_air, int width, struct ft8_bar *out);

/* ---- the rows */
enum ft8_kind {
    FT8_PLAIN,
    FT8_CQ,                             /* a CQ: green */
    FT8_ME,                             /* our call in it (to us, or ours): red */
};

/* what @text is to us, our call @mycall ("" none: never FT8_ME); a call
 * in <> (hashed, the decoder knew it) counts */
int ft8_kind(const char *text, const char *mycall);

/* the locator @text ends with ("CQ W1AW FN31", "N0CALL W1AW FN31", "N0CALL
 * W1AW R FN31") into @grid (5 bytes): 0, or -1 none (a report, RR73, 73) */
int ft8_msg_grid(const char *text, char *grid);

#endif
