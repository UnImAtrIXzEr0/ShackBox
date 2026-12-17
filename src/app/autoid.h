/* Mode labels on the band scope (SET > Function > Mode Labels on Scope):
 * what the mode detector (include/shackbox_detect.h, linked from
 * libshackbox_modes.a) makes of the receive audio, shown as a short label
 * ("CW", "RTTY 170", "FT8") over the signal on the scope, in all four of
 * its views; a touch on a label opens that mode's receive page, set to the
 * signal. Worked out here without LVGL or the RTOS (autoid.c), for the
 * host tests; the detector's task is autoid_rx.c, the drawing radio_ui.c.
 *
 * It only guesses and only offers: nothing here changes the mode, the
 * frequency or transmits. A touch on a label opens a receive page; only
 * when the signal is outside that page's tone range (CW's pitch 200-1400
 * Hz, say) is the dial moved, and only then, to bring it in.
 *
 * The detector gives one answer every six seconds, for the strongest
 * signal in the receive passband (several strong ones read as "unknown"),
 * so each six seconds label at most one signal; a label stays
 * AUTOID_GONE_MS after its signal was last named, dimmed for the last
 * part, so signals named in turn are labelled together for a while.
 *
 * Its 262 kB are the receivers' shared work area (shackbox_rxmode.h): it
 * runs only while FT8, FT4 and WSPR do not, and gives way to them (FT8 in
 * background, say); the scope then says it is paused. */
#ifndef AUTOID_H
#define AUTOID_H

#include <stdint.h>
#include "menu_nav.h"

/* ---- what a detector answer is labelled */
enum autoid_label {
    AID_NONE,                           /* noise, a carrier, unknown, no answer: no label */
    AID_CW, AID_RTTY, AID_AFSK, AID_HELL, AID_FT8,
    AID_FT4Q,                           /* FT8's answer on one of FT4's dials: "FT4?" */
    AID_PSK31, AID_PSK63, AID_WSPR, AID_SSTV,
    AID_LABELS
};

/* the detector's mode code @code (SBX_DET_*, -1 none) as a label; the
 * radio in USB (@usb) on @dial_hz: FT8 on an FT4 dial (ft8_is_dial) is
 * AID_FT4Q, as the detector does not tell the two apart */
int autoid_label(int code, int usb, uint32_t dial_hz);
/* the label's text into @out (@cap bytes): "CW", "RTTY 170" (@shift_hz,
 * the tones' spacing), "AFSK", "Hell", "FT8", "FT4?", "PSK31", "PSK63",
 * "WSPR", "SSTV"; "" for AID_NONE */
void autoid_text(int label, int shift_hz, char *out, int cap);

/* ---- the audio as radio frequencies */

/* the radio modes the detector runs in (drivers/radio.h RADIO_*): SSB,
 * CW, CW-R, RTTY, AM and FM; not WFM nor the digital voice modes */
int autoid_mode_ok(int radio_mode);

/* How the receiver turns RF into audio (drivers/passband.h passband_rf,
 * radio_rx_side): the upper side (USB, CW, AM, FM): audio = rf - dial +
 * bfo; the lower (LSB, RTTY, whose dial is the mark): audio = dial + bfo
 * - rf. @carrier (AM, FM): the audio is demodulated, not an offset: every
 * signal heard is the one on the dial. */
struct autoid_side {
    int carrier;
    int lower;
    int bfo;                            /* Hz: CW 600, RTTY 2125, else 0 */
};

/* the RF, Hz, of audio @audio_hz heard on @dial_hz (the receiver's: with RIT) */
uint32_t autoid_rf(const struct autoid_side *s, uint32_t dial_hz, int audio_hz);
/* the dial that puts a signal at @rf_hz at audio @audio_hz (carrier: @dial_hz) */
uint32_t autoid_dial_for(const struct autoid_side *s, uint32_t dial_hz, uint32_t rf_hz, int audio_hz);
/* 1: audio @audio_lo..@audio_hi Hz falls inside the receive passband
 * @pb_lo..@pb_hi (Hz from the dial, radio_rx_passband); @pb_lo >= @pb_hi:
 * no passband known, 0. AM and FM: 1 (their audio is what passed). */
int autoid_in_passband(const struct autoid_side *s, int audio_lo, int audio_hi, int pb_lo, int pb_hi);

/* ---- the labels: a few signals, each aged */

#define AUTOID_MARKS   4
#define AUTOID_FADE_MS 12000            /* named this long ago: dimmed */
#define AUTOID_GONE_MS 20000            /* ... this long: gone */
#define AUTOID_SAME_HZ 100              /* an answer this near a label's RF is that signal again */

struct autoid_mark {
    int label;                          /* AID_*; AID_NONE: a free slot */
    uint32_t rf_hz;                     /* the signal's middle */
    int audio_hz;                       /* its (lower) tone as heard, Hz */
    int shift_hz;                       /* RTTY, AFSK: the tones' spacing */
    uint32_t at_ms;                     /* last named (any clock in ms, wrapping) */
};

struct autoid_marks {
    struct autoid_mark m[AUTOID_MARKS];
};

/* the detector named @label at audio @audio_hz (its lower tone, spacing
 * @shift_hz) heard through @s on @dial_hz at @now_ms: a label at its
 * middle's RF, the one already there (AUTOID_SAME_HZ) renewed, else a free
 * slot or the oldest. AID_NONE: nothing changes (the others age). Returns
 * the slot, -1 none. */
int autoid_put(struct autoid_marks *k, int label, const struct autoid_side *s, uint32_t dial_hz,
               int audio_hz, int shift_hz, uint32_t now_ms);

enum { AID_AGE_FRESH, AID_AGE_FADING, AID_AGE_GONE };
/* a label's age at @now_ms: AID_AGE_* (a free slot: GONE) */
int autoid_age(const struct autoid_mark *m, uint32_t now_ms);
/* the gone ones freed; how many are left */
int autoid_expire(struct autoid_marks *k, uint32_t now_ms);
void autoid_clear(struct autoid_marks *k);

/* ---- a touch on a label: the page, set to the signal */

/* The page for PSK31 and PSK63 (psk_ui.h, opened by psk_ui_open_tuned in
 * the mode the label names). With P_NONE a touch would say
 * AUTOID_NO_DECODER instead. */
#define AUTOID_PSK_PAGE P_PSK
#define AUTOID_NO_DECODER "no decoder yet"

/* the pages' tone ranges and the tone a signal is brought to when it is
 * outside them (dig_tune.h, hell_strip.h) */
#define AUTOID_RTTY_MARK 2125           /* the RTTY page's default mark */
#define AUTOID_PSK_LO 200               /* the PSK page's carrier range (psk_ui.c's LO_HZ, HI_HZ) */
#define AUTOID_PSK_HI 3000
#define AUTOID_PSK_HOME 1000            /* and its first carrier */

struct autoid_open {
    enum page page;                     /* P_NONE: no page (see note) */
    int tone_hz;                        /* CW's pitch, RTTY's mark, Hell's tone, PSK's carrier; 0: the page's own */
    int shift_hz, reverse;              /* RTTY: the shift (one of dig_shift_hz), space below the mark */
    int ft4;                            /* the FT8 page: 1 in FT4, 0 in FT8 */
    int psk63;                          /* the PSK page: 1 in PSK63, 0 in PSK31 */
    int32_t move_hz;                    /* the dial moved by this first; 0 not */
    char note[40];                      /* said instead (no page) or as well ("dial moved"); "" none */
};

/* What a touch on @m does, the radio in @radio_mode (RADIO_*) on @dial_hz
 * (the receiver's) through @s; @pitch_hz and @hell_hz the CW and Hell
 * pages' tones now (where a signal is brought when it is outside their
 * range). Receive pages only: CW, RTTY, APRS (AFSK in FM on 144-148 MHz),
 * BBS (AFSK elsewhere: packet), Hell, FT8 (FT4 too), WSPR, SSTV. */
void autoid_open(const struct autoid_mark *m, int radio_mode, uint32_t dial_hz, const struct autoid_side *s,
                 int pitch_hz, int hell_hz, struct autoid_open *out);

/* ---- when it runs */

enum autoid_run {
    AID_RUN,
    AID_OFF,                            /* the setting OFF */
    AID_HIDDEN,                         /* no scope to label: a page over it */
    AID_MODE,                           /* a mode it does not run in (WFM, digital voice) */
    AID_BUSY,                           /* FT8, FT4 or WSPR has (or wants) the work area */
};

struct autoid_in {
    int setting;                        /* SET > Function > Mode Labels on Scope */
    int scope_shown;                    /* the radio's screen with its scope, no page over it */
    int radio_mode;                     /* RADIO_* */
    int ft8_on, wspr_on;                /* FT8 / FT4 (page or background), WSPR asking for the area */
    int owner;                          /* the area's holder now, SBX_RXMODE_* */
};

int autoid_run(const struct autoid_in *in);
/* the scope's note while AID_BUSY, from @in (who has the area): "Mode
 * labels paused: FT8" into @out; "" when not busy */
void autoid_busy_text(const struct autoid_in *in, char *out, int cap);

#endif
