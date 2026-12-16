/* CW for Open705, in Rust (shackbox-modes, crates/shackbox-ffi/src/cw_if.rs).
 * Call from the task that runs the modes, never from an interrupt. No
 * float or double by value (soft-float caller, hard-float library). */
#ifndef OPEN705_CW_H
#define OPEN705_CW_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- keyer ---- */
void o705_cw_set_speed(int wpm, int char_wpm, int weight);  /* 5..60, Farnsworth, 25..75 */
int  o705_cw_send(const char *text);    /* bytes queued, or -1; "<AR>" prosigns */
int  o705_cw_busy(void);                /* 1 while text is queued or going out */
void o705_cw_abort(void);               /* key up now, drop the queue */
int  o705_cw_tick(void);                /* call every 1 ms; 1 = key down, 0 = up */
void o705_cw_set_hang_ms(int ms);       /* T/R hang time after the last mark, default 200 */
int  o705_cw_ptt(void);                 /* 1 = hold transmit (key down, text going out, or hang time) */

/* ---- decoder ---- */
typedef void (*o705_cw_text_cb)(const char *text);
void o705_cw_rx_start(int sample_rate, int pitch_hz);   /* e.g. 8000, 700 */
void o705_cw_rx_samples(const short *x, int n);
void o705_cw_on_text(o705_cw_text_cb cb);   /* '*' unknown pattern, ' ' word gap */
int  o705_cw_rx_wpm(void);                  /* sender's speed as judged */

#ifdef __cplusplus
}
#endif
#endif
