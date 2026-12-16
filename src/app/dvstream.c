/* A D-STAR voice stream from the network: see dvstream.h */
#include "lib.h"
#include "dvstream.h"

#define NONE 0xFFFFFFFFu

/* the slow data's scrambler: the first 24 bits of D-STAR's scrambler,
 * XORed on every slow data triple but the sync's ([K] in dextra.h; the
 * same values as modes/dstar_core.c's SLOW_PN) */
static const uint8_t slow_pn[3] = { 0x70, 0x4F, 0x93 };

void dvs_init(struct dvstream *s)
{
    memset(s, 0, sizeof *s);
    s->half_seq = -1;
    s->end_k = NONE;
}

/* the header's text field @n long into @out: printable, trailing spaces cut */
static void field(const uint8_t *in, int n, char *out)
{
    int end = 0;

    for (int i = 0; i < n; i++) {
        int c = in[i];

        out[i] = (char)(c >= 0x20 && c < 0x7F ? c : '?');
        if (c != ' ')
            end = i + 1;
    }
    out[end] = 0;
}

static void take_header(struct dvstream *s, const uint8_t *h)
{
    /* the radio header's order ([K]; JARL's): flags 3, RPT2, RPT1, UR, MY, MY2 */
    field(h + 3, 8, s->call.rpt2);
    field(h + 11, 8, s->call.rpt1);
    field(h + 19, 8, s->call.ur);
    field(h + 27, 8, s->call.my);
    field(h + 35, 4, s->call.sfx);
    s->have_header = 1;
    s->changed = 1;
}

static void forget_old(struct dvstream *s, uint32_t now)
{
    if (s->ignoring && now - s->ignored_ms > DVS_IDLE_MS)
        s->ignoring = 0;
    if (s->was && now - s->was_ms > DVS_IDLE_MS)
        s->was = 0;
}

/* a packet of a stream we do not play: 1 (and noted) if so */
static int not_ours(struct dvstream *s, uint32_t now, uint16_t id, int last)
{
    if (s->was && id == s->was_id) {
        s->was_ms = now;
        if (last)
            s->was = 0;
        return 1;
    }
    if (s->ignoring && id == s->ignored_id) {
        s->ignored_ms = now;
        if (last)
            s->ignoring = 0;            /* it has ended */
        return 1;
    }
    if (s->active && id != s->id) {     /* a second stream: the first goes on */
        s->ignored++;
        if (!last) {
            s->ignoring = 1;
            s->ignored_id = id;
            s->ignored_ms = now;
        }
        return 1;
    }
    return 0;
}

static void begin(struct dvstream *s, uint32_t now, uint16_t id)
{
    s->active = 1;
    s->id = id;
    s->have_header = 0;
    memset(&s->call, 0, sizeof s->call);
    s->start_ms = s->rx_ms = now;
    for (int i = 0; i < DVS_RING; i++)
        s->slot_k[i] = NONE;
    s->top = 0;
    s->last_seq = 0;
    s->end_k = NONE;
    s->playing = 0;
    s->play_k = s->play_k0 = 0;
    s->have_prev = s->fills = 0;
    s->half_seq = -1;
    s->msg_have = 0;
    s->started = 1;
    s->streams++;
}

static void end(struct dvstream *s, uint32_t now, enum dvs_end how)
{
    s->active = 0;
    s->ended = how;
    s->was = 1;                         /* its stray packets: not a new stream */
    s->was_id = s->id;
    s->was_ms = now;
}

void dvs_header(struct dvstream *s, uint32_t now, uint16_t id, const uint8_t *hdr41)
{
    forget_old(s, now);
    if (not_ours(s, now, id, 0))
        return;
    if (s->active) {                    /* our stream's header again */
        s->rx_ms = now;
        if (!s->have_header)
            take_header(s, hdr41);      /* came late */
        return;
    }
    begin(s, now, id);
    take_header(s, hdr41);
}

/* a 6-byte block of the slow data complete: the message's part */
static void slow_block(struct dvstream *s)
{
    int mini = s->block[0], part = mini & 0x0F;
    char m[21];
    int n = 0;

    if ((mini & 0xF0) != 0x40 || part > 3)
        return;                         /* not the message: GPS, the header resent, filler */
    memcpy(s->msg_buf + part * 5, s->block + 1, 5);
    s->msg_have |= (uint8_t)(1 << part);
    if (s->msg_have != 0x0F)
        return;
    s->msg_have = 0;
    for (int i = 0; i < 20; i++) {
        int c = s->msg_buf[i];

        m[i] = (char)(c >= 0x20 && c < 0x7F ? c : '?');
        if (c != ' ')
            n = i + 1;
    }
    m[n] = 0;
    if (memcmp(m, s->call.msg, (unsigned)n + 1)) {
        memcpy(s->call.msg, m, (unsigned)n + 1);
        s->changed = 1;
    }
}

static void slow_data(struct dvstream *s, int seq, const uint8_t *slow)
{
    uint8_t b[3];

    if (seq == 0) {                     /* the sync, not scrambled: a new superframe */
        s->half_seq = -1;
        return;
    }
    for (int i = 0; i < 3; i++)
        b[i] = slow[i] ^ slow_pn[i];
    if (seq & 1) {                      /* 1, 3, .. 19: a block's first half */
        memcpy(s->block, b, 3);
        s->half_seq = seq;
    } else if (s->half_seq == seq - 1) {
        memcpy(s->block + 3, b, 3);
        s->half_seq = -1;
        slow_block(s);
    } else {
        s->half_seq = -1;               /* the first half was lost */
    }
}

void dvs_voice(struct dvstream *s, uint32_t now, uint16_t id, int seq, int last, const uint8_t *ambe9,
               const uint8_t *slow3)
{
    uint32_t k;
    int in_order = 1;

    if (seq < 0 || seq > 20)
        return;
    forget_old(s, now);
    if (not_ours(s, now, id, last))
        return;
    if (!s->active) {
        if (last)
            return;                     /* a lone end: nothing to play */
        begin(s, now, id);              /* late entry: no header yet */
    }
    s->rx_ms = now;
    if (!s->top) {
        k = 0;
    } else {
        int d = (seq - s->last_seq + 21) % 21;

        if (!d) {
            s->dups++;
            return;
        }
        if (d <= 10) {
            k = s->top - 1 + (uint32_t)d;
            s->lost += (uint32_t)d - 1;
        } else {                        /* behind the newest: late, in its slot if not played yet */
            uint32_t back = (uint32_t)(21 - d);

            if (back > s->top - 1) {
                s->late++;
                return;
            }
            k = s->top - 1 - back;
            if (k < s->play_k || s->slot_k[k % DVS_RING] == k) {
                s->late++;
                return;
            }
            if (s->lost)
                s->lost--;              /* counted lost when the gap was seen */
            in_order = 0;
        }
    }
    if (in_order) {
        if (k - s->play_k >= DVS_RING) {        /* too far ahead: what is older goes */
            s->play_k = s->play_k0 = k - DVS_RING + 1;
            s->play_t0 = now;
        }
        s->top = k + 1;
        s->last_seq = seq;
    }
    memcpy(s->ambe[k % DVS_RING], ambe9, 9);
    s->slot_k[k % DVS_RING] = k;
    s->frames++;
    if (last)
        s->end_k = k;
    if (in_order && slow3)
        slow_data(s, seq, slow3);
}

enum dvs_out dvs_tick(struct dvstream *s, uint32_t now, uint8_t out9[9])
{
    uint32_t due, slot;

    forget_old(s, now);
    if (!s->active)
        return DVS_NOTHING;
    if (now - s->start_ms > DVS_MAX_MS) {
        end(s, now, DVS_TOO_LONG);      /* ignored from now on until it stops */
        return DVS_NOTHING;
    }
    if (now - s->rx_ms > DVS_IDLE_MS) {
        end(s, now, DVS_TIMED_OUT);
        return DVS_NOTHING;
    }
    if (!s->playing) {
        if (s->top - s->play_k < DVS_PREBUF && now - s->start_ms < DVS_PREBUF * DVS_FRAME_MS &&
            s->end_k == NONE)
            return DVS_NOTHING;
        s->playing = 1;
        s->play_t0 = now;
        s->play_k0 = s->play_k;
    }
    due = s->play_t0 + (s->play_k - s->play_k0) * DVS_FRAME_MS;
    if ((int32_t)(now - due) < 0)
        return DVS_NOTHING;
    if (now - due > 5 * DVS_FRAME_MS) { /* the caller was held up: no burst */
        s->play_t0 = now;
        s->play_k0 = s->play_k;
    }
    if (s->end_k != NONE && s->play_k >= s->end_k) {
        end(s, now, DVS_ENDED);
        return DVS_NOTHING;
    }
    if (s->play_k >= s->top) {          /* nothing yet: wait, from now */
        s->play_t0 = now;
        s->play_k0 = s->play_k;
        return DVS_NOTHING;
    }
    slot = s->play_k % DVS_RING;
    s->play_k++;
    if (s->slot_k[slot] == s->play_k - 1) {
        memcpy(out9, s->ambe[slot], 9);
        memcpy(s->prev, out9, 9);
        s->have_prev = 1;
        s->fills = 0;
        return DVS_PLAY;
    }
    if (s->have_prev && s->fills < DVS_FILL_MAX) {
        s->fills++;
        s->filled++;
        memcpy(out9, s->prev, 9);
        return DVS_FILL;
    }
    s->muted++;
    return DVS_MUTE;
}

void dvs_drop(struct dvstream *s, uint32_t now)
{
    if (!s->active)
        return;
    end(s, now, 0);
    s->ended = 0;
    s->started = 0;
}
