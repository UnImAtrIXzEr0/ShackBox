/* FT8 transmit: see ft8_tx.h */
#include <string.h>
#include "FreeRTOS.h"
#include "task.h"
#include "ft8_rx.h"
#include "ft8_tx.h"
#include "gps.h"
#include "lib.h"
#include "log.h"
#include "lvgl.h"
#include "menu_ui.h"
#include "open705_ft8.h"
#include "open705_ft8q.h"
#include "radio.h"
#include "remote.h"
#include "settings.h"
#include "station.h"
#include "tx_guard.h"

#undef LOG_TAG
#define LOG_TAG "ft8"

#define KEY_AT_MS    400                /* into our slot: the symbols start about 0.5 s in */
#define KEY_LATE_MS  2000               /* later than this: this slot is skipped */
#define TX_MAX_S     14                 /* 79 x 0.16 s = 12.64 s, and the margin */
#define CQ_TIMES     5                  /* CQ this often unanswered, then stop (tx_guard's FT8 tries) */
#define TEXT_N       40

extern const struct dv_mode dv_ft8;     /* ft8_mode.c */

enum req { REQ_NONE, REQ_CQ, REQ_ANSWER, REQ_STOP };

static struct {
    int unlocked;                       /* "ft8 unlock" since the start */
    int offset_hz;
    /* the gui's request, for the ft8 task */
    enum req req;
    char req_call[FT8_CALL_MAX + 1];
    int req_snr;
    uint32_t req_slot_s;
    /* the contact */
    int active;
    unsigned parity;                    /* the slots we send in */
    int cq_left;
    /* what to send, in which slot (number in the day; -1 none) */
    char text[TEXT_N];
    int32_t slot;
    /* the transmitter */
    int keyed;
    int went_on;                        /* the transmitter came on for this key-up */
    TickType_t keyed_at;
    char sent[TEXT_N];                  /* the last sent, for the status */
    char note[48];                      /* the last thing gone wrong */
} t = { .offset_hz = FT8_TX_HZ_DEF, .slot = -1 };

static void lock(void)
{
    taskENTER_CRITICAL();
}

static void unlock(void)
{
    taskEXIT_CRITICAL();
}

/* our call and grid: the settings', the grid the GPS's when it has a fix */
static int me(char *call, char *grid)
{
    struct settings s;
    char g[8];

    settings_get(&s);
    memcpy(call, s.ft8_call, sizeof s.ft8_call);
    call[sizeof s.ft8_call - 1] = 0;
    gps_grid(g);
    if (g[0]) {
        memcpy(grid, g, 4);
        grid[4] = 0;
    } else {
        memcpy(grid, s.ft8_grid, 4);
        grid[4] = 0;
    }
    return call[0] && strlen(grid) == 4 ? 0 : -1;
}

/* the gui task: a request may go */
static int can_ask(void)
{
    char call[16], grid[8];

    if (!t.unlocked) {
        menu_ui_note("FT8 TX locked: bench check first");
        return -1;
    }
    if (me(call, grid)) {
        menu_ui_note("FT8: no call or grid (console: ft8 call)");
        return -1;
    }
    return 0;
}

int ft8_tx_cq(void)
{
    if (can_ask())
        return -1;
    lock();
    t.req = REQ_CQ;
    unlock();
    return 0;
}

int ft8_tx_answer(const struct ft8_line *l)
{
    char call[FT8_CALL_MAX + 1];

    if (ft8_sender(l->text, call, sizeof call)) {
        menu_ui_note("FT8: no call to answer in that");
        return -1;
    }
    if (can_ask())
        return -1;
    lock();
    strcpy(t.req_call, call);
    t.req_snr = l->snr_db;
    t.req_slot_s = l->slot_s;
    t.req = REQ_ANSWER;
    unlock();
    return 0;
}

void ft8_tx_stop(void)
{
    lock();
    t.req = REQ_STOP;
    t.slot = -1;
    unlock();
    if (t.keyed)
        radio_want_tx = 0;
}

int ft8_tx_locked(void)
{
    return !t.unlocked;
}

int ft8_tx_offset(void)
{
    return t.offset_hz;
}

void ft8_tx_set_offset(int hz)
{
    t.offset_hz = hz < 300 ? 300 : hz > 2600 ? 2600 : hz;
}

int ft8_tx_on_air(void)
{
    return t.keyed;
}

/* the slot after now (or this one, if it is still early enough) with
 * @parity, as a number in the day */
static int32_t next_slot(unsigned parity)
{
    int32_t utc = ft8_rx_utc_ms();
    int32_t n;

    if (utc < 0)
        return -1;
    n = utc / 15000 + (utc % 15000 > KEY_AT_MS - 100);
    if ((unsigned)(n & 1) != parity)
        n++;
    return n % 5760;
}

/* the sequencer's next message, for slot @n */
static void schedule(int32_t n)
{
    uint8_t buf[TEXT_N];
    int len = o705_ft8q_next_tx(buf, sizeof buf - 1);

    if (len <= 0) {                     /* nothing more: the contact is over */
        lock();
        t.active = 0;
        t.slot = -1;
        unlock();
        return;
    }
    buf[len] = 0;
    lock();
    memcpy(t.text, buf, (size_t)len + 1);
    t.slot = n;
    unlock();
}

/* the ft8 task: start the contact asked for */
static void begin(enum req r)
{
    char call[16], grid[8];

    if (me(call, grid) || o705_ft8q_init(call, grid)) {
        lv_snprintf(t.note, sizeof t.note, "bad call or grid: %s %s", call, grid);
        return;
    }
    if (r == REQ_CQ) {
        int32_t utc = ft8_rx_utc_ms();

        o705_ft8q_call_cq();
        /* the next slot to come, whichever its turn */
        t.parity = (unsigned)(utc / 15000 + (utc % 15000 > KEY_AT_MS - 100)) & 1u;
        t.cq_left = CQ_TIMES;
    } else {
        o705_ft8q_answer(t.req_call, t.req_snr);
        t.parity = FT8_PARITY(t.req_slot_s) ^ 1u;  /* the other turn to theirs */
        t.cq_left = 0;
    }
    t.active = 1;
    t.note[0] = 0;
    schedule(next_slot(t.parity));
}

void ft8_tx_work(void)
{
    enum req r;

    lock();
    r = t.req;
    t.req = REQ_NONE;
    unlock();
    if (r == REQ_STOP) {
        o705_ft8q_abort();
        t.active = 0;
    } else if (r == REQ_CQ || r == REQ_ANSWER) {
        begin(r);
    }
}

int ft8_tx_hurry(void)
{
    return t.active;
}

int ft8_tx_ours(uint32_t slot_s)
{
    return t.active && FT8_PARITY(slot_s) == t.parity;
}

void ft8_tx_heard(const char *text, int snr_db)
{
    if (t.active && o705_ft8q_hear(text, snr_db) == 1)
        tx_guard_auto_reply(TXG_SRC_FT8);       /* they answered: the tries start again */
}

void ft8_tx_heard_done(uint32_t slot_s)
{
    int32_t n = (int32_t)(FT8_SLOT_OF(slot_s) + 1) % 5760;

    if (!t.active || (unsigned)(n & 1) != t.parity)
        return;
    if (o705_ft8q_state() == 1 && --t.cq_left <= 0) {   /* CQ: nobody came */
        o705_ft8q_abort();
        t.active = 0;
        lv_snprintf(t.note, sizeof t.note, "CQ %d times, no answer", CQ_TIMES);
        return;
    }
    schedule(n);
}

void ft8_tx_poll(void)
{
    int32_t utc = ft8_rx_utc_ms(), cur, into;

    if (t.keyed) {                      /* let go once the symbols are out */
        TickType_t on = xTaskGetTickCount() - t.keyed_at;

        if ((on > pdMS_TO_TICKS(1000) && !o705_ft8_tx_pending()) || on > pdMS_TO_TICKS(TX_MAX_S * 1000) ||
            !t.unlocked)
            radio_want_tx = 0;
        if (radio_tx.on)
            t.went_on = 1;
        if (on > pdMS_TO_TICKS(500) && !radio_tx.on) {
            t.keyed = 0;
            radio_tx_digital = 0;
            if (!t.went_on) {           /* refused (tx_guard's note says why): the contact ends */
                lock();
                t.req = REQ_STOP;
                t.slot = -1;
                unlock();
                lv_snprintf(t.note, sizeof t.note, "transmit refused: contact stopped");
            }
        }
        return;
    }
    if (utc < 0 || t.slot < 0)
        return;
    cur = utc / 15000;
    into = utc % 15000;
    if (t.slot != cur)
        return;
    if (into < KEY_AT_MS)
        return;
    if (into > KEY_LATE_MS || !t.unlocked) {
        lock();
        t.slot = -1;
        unlock();
        lv_snprintf(t.note, sizeof t.note, "too late for the slot: skipped");
        return;
    }
    if (o705_ft8_set_message(t.text)) {
        lv_snprintf(t.note, sizeof t.note, "can't send \"%s\"", t.text);
        lock();
        t.slot = -1;
        unlock();
        return;
    }
    o705_ft8_set_offset_hz(t.offset_hz);
    strcpy(t.sent, t.text);
    lock();
    t.slot = -1;
    unlock();
    radio_tx_digital = 1;
    t.went_on = 0;
    t.keyed = 1;
    t.keyed_at = xTaskGetTickCount();
    radio_tx_ask(TX_MAX_S, TXG_SRC_FT8);     /* tx_guard.h: FT8's limits */
    LOGI("TX %s at %d Hz, %ld ms into the slot", t.sent, t.offset_hz, (long)into);
}

const struct dv_mode *ft8_tx_mode(void)
{
    return radio_tx_digital ? &dv_ft8 : 0;
}

void ft8_tx_status(char *out, int size)
{
    if (!t.unlocked)
        lv_snprintf(out, size, "TX locked (bench check first)");
    else if (t.keyed)
        lv_snprintf(out, size, "TX %s", t.sent);
    else if (t.note[0] && !t.active)
        lv_snprintf(out, size, "TX: %s", t.note);
    else if (t.active && t.slot >= 0)
        lv_snprintf(out, size, "next %02ld:%02ld %s", (long)(t.slot * 15 / 60 % 60), (long)(t.slot * 15 % 60),
                    t.text);
    else if (t.active)
        lv_snprintf(out, size, "TX waiting for an answer");
    else
        lv_snprintf(out, size, "TX ready at %d Hz", t.offset_hz);
}

int ft8_cmd(int argc, char **argv)
{
    struct settings s;

    if (argc >= 2 && same_text(argv[0], "call")) {
        char c[STATION_CALL_MAX + 1];

        if (station_call(argv[1], c, sizeof c)) {
            say("not a call: 3 to %d letters, digits and '/'\n", STATION_CALL_MAX);
            return CMD_USAGE;
        }
        settings_get(&s);
        memset(s.ft8_call, 0, sizeof s.ft8_call);
        memcpy(s.ft8_call, c, strlen(c));
        settings_set(&s);
    } else if (argc >= 2 && same_text(argv[0], "grid")) {
        char g[STATION_GRID_LEN + 1];

        if (station_grid(argv[1], g)) {
            say("not a grid square: two letters A..R, two digits (FN31)\n");
            return CMD_USAGE;
        }
        settings_get(&s);
        memset(s.ft8_grid, 0, sizeof s.ft8_grid);
        memcpy(s.ft8_grid, g, STATION_GRID_LEN);
        settings_set(&s);
    } else if (argc >= 1 && same_text(argv[0], "unlock") && !tx_guard_console_ok("unlock", remote_local())) {
        say("ft8 unlock: refused; the USB console only (not Wi-Fi or Bluetooth)\n");
    } else if (argc >= 1 && same_text(argv[0], "unlock")) {
        t.unlocked = 1;
        LOGW("FT8 TX unlocked from the console");
    } else if (argc >= 1 && same_text(argv[0], "lock")) {
        t.unlocked = 0;
        ft8_tx_stop();
    } else if (argc >= 2 && same_text(argv[0], "offset")) {
        int ok;
        uint32_t hz = parse_number(argv[1], 10, &ok);

        if (!ok)
            return CMD_USAGE;
        ft8_tx_set_offset((int)hz);
    } else if (argc) {
        return CMD_USAGE;
    }
    {
        char call[16], grid[8], st[64];

        me(call, grid);
        ft8_tx_status(st, sizeof st);
        say("FT8 TX %s; call %s, grid %s, offset %d Hz, power %d %%\n%s\n",
            t.unlocked ? "UNLOCKED" : "locked", call[0] ? call : "(none)", grid[0] ? grid : "(none)",
            t.offset_hz, radio_tx_power, st);
    }
    return CMD_OK;
}
