/* Mode labels on the band scope: see autoid.h */
#include "autoid.h"
#include "dig_tune.h"
#include "ft8_view.h"
#include "hell_strip.h"
#include "open705_detect.h"
#include "open705_rxmode.h"
#include "radio.h"

int autoid_label(int code, int usb, uint32_t dial_hz)
{
    switch (code) {
    case O705_DET_CW: return AID_CW;
    case O705_DET_RTTY: return AID_RTTY;
    case O705_DET_AFSK1200: return AID_AFSK;
    case O705_DET_HELL: return AID_HELL;
    case O705_DET_FT8: return usb && ft8_is_dial(dial_hz, 1) ? AID_FT4Q : AID_FT8;
    case O705_DET_PSK31: return AID_PSK31;
    case O705_DET_PSK63: return AID_PSK63;
    case O705_DET_WSPR: return AID_WSPR;
    case O705_DET_SSTV: return AID_SSTV;
    default: return AID_NONE;          /* noise, carrier, unknown, none yet, a code added later */
    }
}

static void put_text(char *out, int cap, const char *a, int n)
{
    int i = 0;

    if (cap <= 0)
        return;
    for (; *a && i < cap - 1; a++)
        out[i++] = *a;
    if (n > 0) {                        /* " 170" */
        char d[8];
        int k = 0;

        while (n && k < (int)sizeof d) {
            d[k++] = (char)('0' + n % 10);
            n /= 10;
        }
        if (i < cap - 1)
            out[i++] = ' ';
        while (k && i < cap - 1)
            out[i++] = d[--k];
    }
    out[i] = 0;
}

void autoid_text(int label, int shift_hz, char *out, int cap)
{
    static const char *const name[AID_LABELS] = {
        "", "CW", "RTTY", "AFSK", "Hell", "FT8", "FT4?", "PSK31", "PSK63", "WSPR", "SSTV",
    };

    if (label < 0 || label >= AID_LABELS)
        label = AID_NONE;
    put_text(out, cap, name[label], label == AID_RTTY ? shift_hz : 0);
}

int autoid_mode_ok(int radio_mode)
{
    switch (radio_mode) {
    case RADIO_LSB: case RADIO_USB: case RADIO_CW: case RADIO_CWR: case RADIO_RTTY: case RADIO_AM: case RADIO_FM:
        return 1;
    default:
        return 0;
    }
}

uint32_t autoid_rf(const struct autoid_side *s, uint32_t dial_hz, int audio_hz)
{
    if (s->carrier)
        return dial_hz;
    if (s->lower)
        return (uint32_t)((int64_t)dial_hz + s->bfo - audio_hz);
    return (uint32_t)((int64_t)dial_hz + audio_hz - s->bfo);
}

uint32_t autoid_dial_for(const struct autoid_side *s, uint32_t dial_hz, uint32_t rf_hz, int audio_hz)
{
    if (s->carrier)
        return dial_hz;
    if (s->lower)                       /* audio = dial + bfo - rf */
        return (uint32_t)((int64_t)rf_hz + audio_hz - s->bfo);
    return (uint32_t)((int64_t)rf_hz - audio_hz + s->bfo);    /* audio = rf - dial + bfo */
}

int autoid_in_passband(const struct autoid_side *s, int audio_lo, int audio_hi, int pb_lo, int pb_hi)
{
    int a, b;

    if (s->carrier)
        return 1;
    if (pb_lo >= pb_hi)
        return 0;
    /* the RF offsets from the dial of both ends */
    a = s->lower ? s->bfo - audio_lo : audio_lo - s->bfo;
    b = s->lower ? s->bfo - audio_hi : audio_hi - s->bfo;
    if (a > b) {
        int t = a;

        a = b;
        b = t;
    }
    return a >= pb_lo && b <= pb_hi;
}

/* ---- the labels */

static int32_t diff(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b);
}

int autoid_put(struct autoid_marks *k, int label, const struct autoid_side *s, uint32_t dial_hz,
               int audio_hz, int shift_hz, uint32_t now_ms)
{
    uint32_t rf;
    int slot = -1;

    if (label <= AID_NONE || label >= AID_LABELS)
        return -1;
    if (label != AID_RTTY && label != AID_AFSK)
        shift_hz = 0;
    rf = autoid_rf(s, dial_hz, audio_hz + shift_hz / 2);
    for (int i = 0; i < AUTOID_MARKS && slot < 0; i++) {   /* that signal again */
        int32_t d = diff(k->m[i].rf_hz, rf);

        if (k->m[i].label != AID_NONE && d <= AUTOID_SAME_HZ && d >= -AUTOID_SAME_HZ)
            slot = i;
    }
    for (int i = 0; i < AUTOID_MARKS && slot < 0; i++)     /* a free slot */
        if (k->m[i].label == AID_NONE || autoid_age(&k->m[i], now_ms) == AID_AGE_GONE)
            slot = i;
    if (slot < 0) {                     /* the oldest */
        slot = 0;
        for (int i = 1; i < AUTOID_MARKS; i++)
            if (diff(now_ms, k->m[i].at_ms) > diff(now_ms, k->m[slot].at_ms))
                slot = i;
    }
    k->m[slot].label = label;
    k->m[slot].rf_hz = rf;
    k->m[slot].audio_hz = audio_hz;
    k->m[slot].shift_hz = shift_hz;
    k->m[slot].at_ms = now_ms;
    return slot;
}

int autoid_age(const struct autoid_mark *m, uint32_t now_ms)
{
    int32_t a = diff(now_ms, m->at_ms);

    if (m->label == AID_NONE || a >= AUTOID_GONE_MS)
        return AID_AGE_GONE;
    return a >= AUTOID_FADE_MS ? AID_AGE_FADING : AID_AGE_FRESH;
}

int autoid_expire(struct autoid_marks *k, uint32_t now_ms)
{
    int n = 0;

    for (int i = 0; i < AUTOID_MARKS; i++) {
        if (autoid_age(&k->m[i], now_ms) == AID_AGE_GONE)
            k->m[i].label = AID_NONE;
        else
            n++;
    }
    return n;
}

void autoid_clear(struct autoid_marks *k)
{
    for (int i = 0; i < AUTOID_MARKS; i++)
        k->m[i].label = AID_NONE;
}

/* ---- a touch on a label */

static void note(struct autoid_open *o, const char *a, const char *b)
{
    int i = 0;

    for (; a && *a && i < (int)sizeof o->note - 1; a++)
        o->note[i++] = *a;
    for (; b && *b && i < (int)sizeof o->note - 1; b++)
        o->note[i++] = *b;
    o->note[i] = 0;
}

/* the tone a page is set to: the signal's @audio_hz when in @lo..@hi (the
 * dial left alone), else @home with the dial moved to bring it there */
static void tone_in(struct autoid_open *o, uint32_t dial_hz, const struct autoid_side *s,
                    int audio_hz, int lo, int hi, int home)
{
    if (s->carrier || (audio_hz >= lo && audio_hz <= hi)) {
        o->tone_hz = audio_hz < lo ? lo : audio_hz > hi ? hi : audio_hz;
        return;
    }
    o->tone_hz = home;
    o->move_hz = diff(autoid_dial_for(s, dial_hz, autoid_rf(s, dial_hz, audio_hz), home), dial_hz);
}

static int nearest_shift(int hz)
{
    int best = 0;

    for (int i = 1; i < DIG_SHIFTS; i++) {
        int d = dig_shift_hz[i] - hz, e = dig_shift_hz[best] - hz;

        if ((d < 0 ? -d : d) < (e < 0 ? -e : e))
            best = i;
    }
    return dig_shift_hz[best];
}

void autoid_open(const struct autoid_mark *m, int radio_mode, uint32_t dial_hz, const struct autoid_side *s,
                 int pitch_hz, int hell_hz, struct autoid_open *out)
{
    char name[12];

    out->page = P_NONE;
    out->tone_hz = out->shift_hz = out->reverse = out->ft4 = out->psk63 = 0;
    out->move_hz = 0;
    out->note[0] = 0;
    autoid_text(m->label, m->shift_hz, name, sizeof name);
    switch (m->label) {
    case AID_CW:
        out->page = P_CW;
        tone_in(out, dial_hz, s, m->audio_hz, DIG_CW_MIN, DIG_CW_MAX, dig_cw_pitch(pitch_hz));
        break;
    case AID_RTTY: {
        /* the mark is the higher RF: the lower tone on the lower side,
         * the upper tone on the upper (the space below it: reverse) */
        int shift = nearest_shift(m->shift_hz), mark;

        out->page = P_RTTY;
        out->shift_hz = shift;
        out->reverse = !s->lower;
        mark = s->lower ? m->audio_hz : m->audio_hz + m->shift_hz;
        /* both tones in the page's range: the mark there, else the
         * default mark with the dial moved */
        if (s->carrier || (mark >= DIG_RTTY_LO && mark <= DIG_RTTY_HI &&
                           dig_space_hz(mark, shift, out->reverse) >= DIG_RTTY_LO &&
                           dig_space_hz(mark, shift, out->reverse) <= DIG_RTTY_HI)) {
            out->tone_hz = mark;
        } else {
            out->tone_hz = AUTOID_RTTY_MARK;
            out->move_hz = diff(autoid_dial_for(s, dial_hz, autoid_rf(s, dial_hz, mark), AUTOID_RTTY_MARK), dial_hz);
        }
        break;
    }
    case AID_AFSK:
        /* 1200 baud AFSK: APRS in FM on 2 m, else packet (the BBS's page) */
        out->page = radio_mode == RADIO_FM && dial_hz >= 144000000u && dial_hz <= 148000000u ? P_APRS : P_BBS;
        break;
    case AID_HELL:
        out->page = P_HELL;
        tone_in(out, dial_hz, s, m->audio_hz, HELL_TONE_MIN, HELL_TONE_MAX, hell_tone(hell_hz));
        out->tone_hz = hell_tone(out->tone_hz);
        break;
    case AID_FT8:
    case AID_FT4Q:
        out->page = P_FT8;
        out->ft4 = m->label == AID_FT4Q;
        break;
    case AID_WSPR:
        out->page = P_WSPR;
        break;
    case AID_SSTV:
        out->page = P_SSTV;
        break;
    case AID_PSK31:
    case AID_PSK63:
        out->page = AUTOID_PSK_PAGE;
        if (out->page == P_NONE) {
            note(out, name, ": " AUTOID_NO_DECODER);
            break;
        }
        /* the carrier on the signal; the page's AFC takes it from there */
        out->psk63 = m->label == AID_PSK63;
        tone_in(out, dial_hz, s, m->audio_hz, AUTOID_PSK_LO, AUTOID_PSK_HI, AUTOID_PSK_HOME);
        break;
    default:
        break;
    }
    if (out->move_hz && !out->note[0])
        note(out, name, ": the dial moved to bring it in");
}

/* ---- when it runs */

int autoid_run(const struct autoid_in *in)
{
    if (!in->setting)
        return AID_OFF;
    if (!in->scope_shown)
        return AID_HIDDEN;
    if (!autoid_mode_ok(in->radio_mode))
        return AID_MODE;
    if (in->ft8_on || in->wspr_on || (in->owner != O705_RXMODE_NONE && in->owner != O705_RXMODE_DETECT))
        return AID_BUSY;
    return AID_RUN;
}

void autoid_busy_text(const struct autoid_in *in, char *out, int cap)
{
    /* the holder first; one only asking: the one asking */
    const char *who = in->owner == O705_RXMODE_FT8 ? "FT8"
                      : in->owner == O705_RXMODE_FT4 ? "FT4"
                      : in->owner == O705_RXMODE_WSPR ? "WSPR"
                      : in->ft8_on ? "FT8"
                      : in->wspr_on ? "WSPR" : "";
    char t[32] = "Labels paused";
    int i = sizeof "Labels paused" - 1;

    if (cap <= 0)
        return;
    out[0] = 0;
    if (autoid_run(in) != AID_BUSY)
        return;
    if (*who) {
        t[i++] = ':';
        t[i++] = ' ';
        while (*who)
            t[i++] = *who++;
        t[i] = 0;
    }
    put_text(out, cap, t, 0);
}
