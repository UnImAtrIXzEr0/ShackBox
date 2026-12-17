/* The log to the SD card (log_card.h). */
#define LOG_TAG "log"
#include "board.h"
#include "errors.h"
#include "fat.h"
#include "lib.h"
#include "log.h"
#include "log_card.h"
#include "remote.h"
#include "sd_paths.h"

#define DATE 0x5D90                     /* 2026-12-16: when nobody gives the date */

const char *const log_card_names[LOG_CARD_FILES] = { SDP_LOG0, SDP_LOG1, SDP_LOG2, SDP_LOG3 };

void (*log_card_stamp)(uint16_t *date, uint16_t *time);

static struct {
    int stopped;                        /* an E_ code: the card log has stopped */
    int slow;                           /* it stopped for a slow write */
    int size_known;
    uint32_t size;                      /* LOG.TXT's */
    uint32_t written;                   /* bytes this run */
    uint32_t last_ms, urgent_ms;        /* the last write, the last for an E or W line */
    int started;                        /* log_card_poll() has its first time */
} c;

static char buf[LOG_CARD_STEP + 1] __attribute__((aligned(4)));

static void stop(int r, const char *why)
{
    c.stopped = r ? r : E_TIMEOUT;
    /* in RAM only now: the console's "log" still has it */
    LOGW("the card log stopped: %s (%s); the log is in RAM only", why, error_name(c.stopped));
}

/* LOG.TXT to LOG1.TXT, and the others on; the oldest goes. Each step one
 * directory sector: a power cut in between leaves every file whole. */
static int rotate(void)
{
    int r = fat_done(fat_delete(ic705_dir, log_card_names[LOG_CARD_FILES - 1]));

    if (r && r != E_NOFILE)
        return r;
    for (int i = LOG_CARD_FILES - 2; i >= 0; i--)
        if ((r = fat_rename(ic705_dir, log_card_names[i], log_card_names[i + 1])) && r != E_NOFILE)
            return r;
    c.size = 0;
    return 0;
}

/* whole lines from *@from on into buf, as text: their length (*@from moved
 * past them) */
static int fill(uint32_t *from)
{
    uint32_t oldest = log_oldest();
    int n = 0;

    if (*from - oldest > log_head() - oldest) {     /* before the oldest kept: overwritten */
        n = format(buf, sizeof buf, "[%lu bytes of the log were lost before they reached the card]\n",
                   (unsigned long)(oldest - *from));
        *from = oldest;
    }
    while (n + LOG_LINE_MAX + 1 <= LOG_CARD_STEP) {
        int k = log_read_line(from, buf + n, LOG_CARD_STEP + 1 - n);

        if (!k)
            break;
        for (int i = 0; i < k; i++) {
            unsigned char ch = (unsigned char)buf[n + i];

            if ((ch < ' ' && ch != '\n' && ch != '\t') || ch == 0x7F)
                buf[n + i] = '.';
        }
        n += k;
    }
    return n;
}

/* one write, of up to LOG_CARD_STEP bytes: 1 written, 0 nothing to, or an
 * E_ code (the card log has stopped) */
static int step(void)
{
    uint16_t date = DATE, time = 0;
    uint32_t from = log_saved(), t0, cl;
    int n, r;

    if (c.stopped)
        return c.stopped;
    if (!ic705_dir || from == log_head())
        return 0;
    t0 = ticks();
    if (!c.size_known) {
        r = fat_find_in(ic705_dir, log_card_names[0], 0, &cl, &c.size);
        if (r == E_NOFILE)
            c.size = 0;
        else if (r) {
            stop(r, log_card_names[0]);
            return c.stopped;
        }
        c.size_known = 1;
    }
    if (!(n = fill(&from)))
        return 0;
    if (log_card_stamp)
        log_card_stamp(&date, &time);
    if (c.size && c.size + n > LOG_CARD_FILE_MAX && (r = rotate())) {
        stop(r, "the files' rotation");
        return c.stopped;
    }
    if ((r = fat_append(ic705_dir, log_card_names[0], (const uint8_t *)buf, n, date, time))) {
        stop(r, log_card_names[0]);
        return c.stopped;
    }
    c.size += n;
    c.written += n;
    log_set_saved(from);
    if (ticks() - t0 > LOG_CARD_TIMEOUT_MS * TICKS_PER_MS) {
        c.slow = 1;
        stop(E_TIMEOUT, "a write took too long");
        return c.stopped;
    }
    return 1;
}

int log_card_poll(uint32_t now_ms)
{
    uint32_t waiting = log_head() - log_saved();
    int r, urgent = log_urgent() && now_ms - c.urgent_ms >= LOG_CARD_URGENT_MS;

    if (c.stopped || !ic705_dir || !waiting)
        return 0;
    if (!c.started) {                   /* the first poll: what BOOT.BIN left, at once */
        c.started = 1;
        urgent = 1;
    }
    if (!urgent && waiting < LOG_CARD_BATCH && now_ms - c.last_ms < LOG_CARD_EVERY_MS)
        return 0;
    if (urgent)
        c.urgent_ms = now_ms;
    c.last_ms = now_ms;
    r = step();
    return r < 0 ? r : r > 0;
}

int log_card_save_all(uint32_t budget_ms)
{
    uint32_t t0 = ticks();
    int r;

    while ((r = step()) > 0)
        if (ticks() - t0 > budget_ms * TICKS_PER_MS)
            return 0;                   /* the rest at the next poll */
    return r;
}

int log_card_on(void)
{
    return !c.stopped;
}

void log_card_info(void)
{
    if (!ic705_dir)
        say("card log: no card\n");
    else if (c.stopped)
        say("card log: stopped (%s%s); %lu bytes written this run\n", error_name(c.stopped),
            c.slow ? ", a slow write" : "", (unsigned long)c.written);
    else
        say("card log: " SDP_OLD_PATH "\\%s, %lu bytes; %lu written this run, %lu waiting\n",
            log_card_names[0], (unsigned long)c.size, (unsigned long)c.written,
            (unsigned long)(log_head() - log_saved()));
}
