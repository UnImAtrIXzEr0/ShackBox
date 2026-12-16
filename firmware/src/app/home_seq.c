/* The DTMF digits into codes: see home_seq.h */
#include "home_seq.h"
#include "lib.h"

void home_seq_init(struct home_seq *s)
{
    memset(s, 0, sizeof *s);
}

uint32_t home_seq_locked(struct home_seq *s, uint32_t now)
{
    uint32_t gone;

    if (!s->locked)
        return 0;
    gone = now - s->locked_at;
    if (gone >= s->lock_ms) {
        s->locked = 0;
        return 0;
    }
    return s->lock_ms - gone;
}

/* the PIN at the start of the entry: compared in full, whatever differs */
static int pin_ok(const struct home_seq *s, const char *pin, int pin_len)
{
    int diff = s->n < pin_len;

    for (int i = 0; i < pin_len; i++)
        diff |= (i < s->n ? s->buf[i] : 0) ^ pin[i];
    return !diff;
}

enum home_seq_result home_seq_digit(struct home_seq *s, int digit, uint32_t now, const char *pin, int lock_n,
                                    uint32_t lock_ms, char *code)
{
    int pin_len = (int)strlen(pin);

    code[0] = 0;
    if (s->active && now - s->last_ms > HOME_SEQ_DIGIT_MS)
        s->active = 0;                  /* left too long: dropped */
    s->last_ms = now;
    if (digit == '*') {
        s->active = 1;
        s->n = s->overflow = 0;
        return HS_NONE;
    }
    if (!s->active)
        return HS_NONE;
    if (digit != '#') {
        if (s->n < HOME_SEQ_MAX)
            s->buf[s->n++] = (char)digit;
        else
            s->overflow = 1;
        return HS_NONE;
    }
    s->active = 0;
    if (home_seq_locked(s, now))
        return HS_LOCKED;
    if (!pin_len)
        return HS_NO_PIN;
    if (s->overflow || s->n - pin_len > HOME_CODE_MAX || !pin_ok(s, pin, pin_len)) {
        if (++s->wrong >= lock_n) {
            s->wrong = 0;
            s->locked = 1;
            s->locked_at = now;
            s->lock_ms = lock_ms;
            return HS_LOCKED_NOW;
        }
        return HS_BAD_PIN;
    }
    s->wrong = 0;
    memcpy(code, s->buf + pin_len, (unsigned)(s->n - pin_len));
    code[s->n - pin_len] = 0;
    return HS_CODE;
}

const char *home_seq_name(enum home_seq_result r)
{
    switch (r) {
    case HS_CODE:
        return "PIN right";
    case HS_BAD_PIN:
        return "wrong PIN";
    case HS_LOCKED_NOW:
        return "wrong PIN: locked";
    case HS_LOCKED:
        return "refused: locked";
    case HS_NO_PIN:
        return "refused: no #pin in HOME.CSV";
    default:
        return "";
    }
}
