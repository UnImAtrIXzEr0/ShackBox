/* Commands with data after them, sent or received a part at a time from
 * remote_poll(), so that nothing waits:
 *
 *   put NAME SIZE CRC [DATE TIME]   SIZE bytes after "ready" to \IC-705\NAME
 *                                   (or a file of in_dir[], below: SAT\TLE.TXT)
 *   load ADDR SIZE CRC              SIZE bytes after "ready" into RAM at ADDR
 *   shot                            "shot 480 272 RGB565 N", then N bytes
 *
 * Received data wait in the staging area (put) or go straight to RAM (load)
 * and are checked against their CRC-32 at the end; a file reaches the card
 * only if it is right, and BOOT.BIN and APP.BIN only with a valid header.
 * A put bigger than the staging area (the ID database, an APP.BIN over
 * 1.5 MB) goes to the card a piece at a time as it arrives, to clusters of
 * its own that become the file only at the end, if the CRC is right: one
 * directory sector written, so that the old file stays whole until then.
 * A big BOOT.BIN or APP.BIN is checked as it goes, its header in the first
 * piece and its image CRC piece by piece; with a bad header the rest is
 * taken in (not left for the command line) but not written. */
#include "board.h"
#include "errors.h"
#include "fat.h"
#include "lib.h"
#include "remote.h"
#include "sd_paths.h"

#define GIVE_UP  (5 * TICKS_PER_SEC)    /* no data for this long: the host left */
#define DEFAULT_DATE 0x5B87             /* 2025-12-07, for a put without one */
#define GR2_BASE REG32(0xFCFF770C)      /* VDC5: the frame buffer on show */
#define PIECE    0x100000u              /* a big put: written a MB at a time */

static struct {
    int active;
    int to_card;                        /* put: to the card; load: RAM only */
    uint8_t *dest;
    char name[13];                      /* "APP.BIN", or "SAT\TLE.TXT" (in_dir) */
    int sub;                            /* put: in_dir[sub]'s file; -1: in \IC-705 itself */
    uint32_t size, crc, got, last;
    uint16_t date, time;
    int big;                            /* bigger than the staging area */
    uint32_t fill, run;                 /* big: in STAGE now; the CRC so far */
    uint32_t limit;                     /* big BOOT.BIN, APP.BIN: where it must end; else 0 */
    uint32_t image;                     /* big, limit: the image's CRC so far */
    const char *why;                    /* big, limit: what is wrong with its header */
    struct header head;                 /* big, limit: its header */
    struct fat_stream stream;           /* big: on the card so far */
} rx;

static struct {
    const uint8_t *p;
    uint32_t left, last;
} tx;

int transfer_busy(void)
{
    return rx.active || tx.left;
}

void transfer_cancel(void)
{
    rx.active = 0;
    tx.left = 0;
}

static void receive_start(uint8_t *dest)
{
    rx.dest = dest;
    rx.got = 0;
    rx.fill = 0;
    rx.run = 0;
    rx.image = 0;
    rx.why = 0;
    rx.last = ticks();
    rx.active = 1;
    say("ready\n");
}

/* an 8.3 name of letters, digits, '_' and '-' */
static int good_name(const char *s)
{
    int base = 0, ext = -1;

    for (; *s; s++) {
        int ok = (*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') ||
                 (*s >= '0' && *s <= '9') || *s == '_' || *s == '-';

        if (*s == '.' && ext < 0) {
            ext = 0;
            continue;
        }
        if (!ok)
            return 0;
        if (ext < 0)
            base++;
        else
            ext++;
    }
    return base >= 1 && base <= 8 && ext <= 3 && ext != 0;
}

/* The only files a put writes in a folder of \IC-705 rather than in it,
 * each up to its size: the SAT page's (docs/SAT.md), refreshed weekly
 * without a card reader. Any other folder, any other name in this one,
 * "..", a second level: refused, as every name with a slash always was.
 * The folder is made if missing, once the data are right. */
static const struct {
    const char *dir, *name;
    uint32_t max;
} in_dir[] = {
    { SDP_SAT_DIR, SDP_SAT_TLE,  SDP_SAT_TLE_MAX },
    { SDP_SAT_DIR, SDP_SAT_SATS, SDP_SAT_SATS_MAX },
};
#define N_IN_DIR ((int)(sizeof in_dir / sizeof in_dir[0]))

/* @s, FOLDER\NAME or FOLDER/NAME in any case, as "FOLDER\NAME" into @out
 * (13 bytes) if it is one of in_dir[]: its index; else -1 */
static int in_dir_file(const char *s, char *out)
{
    char up[13], want[24];
    int n;

    for (n = 0; s[n]; n++) {
        if (n == (int)sizeof up - 1)
            return -1;                  /* longer than any of them */
        up[n] = s[n] == '/' ? '\\' : s[n] >= 'a' && s[n] <= 'z' ? s[n] - 32 : s[n];
    }
    up[n] = 0;
    for (int i = 0; i < N_IN_DIR; i++) {
        format(want, sizeof want, "%s\\%s", in_dir[i].dir, in_dir[i].name);
        if (same_text(up, want)) {
            format(out, 13, "%s", want);
            return i;
        }
    }
    return -1;
}

/* a card error after the new entry (or the deletion) was written: the
 * file is right, its old clusters lost until a PC's disk check */
static void not_freed(const char *name)
{
    say("warning: card error freeing the old %s's space; a disk check on a PC"
        " (chkdsk /f, fsck.fat -a) gets it back\n", name);
}

int cmd_rm(int argc, char **argv)
{
    int r;

    if (!good_name(argv[0]))
        return CMD_USAGE;
    if (!ic705_dir && card_open()) {
        say("error: card: %s\n", card_info);
        return CMD_OK;
    }
    if ((r = fat_delete(ic705_dir, argv[0])) && r != E_NOTFREED)
        say("error: %s: %s\n", argv[0], error_name(r));
    else
        say("ok %s deleted\n", argv[0]);
    if (r == E_NOTFREED)
        not_freed(argv[0]);
    return CMD_OK;
}

int cmd_put(int argc, char **argv)
{
    int ok1, ok2, ok3 = 1, ok4 = 1, i;

    rx.size = parse_number(argv[1], 10, &ok1);
    rx.crc = parse_number(argv[2], 16, &ok2);
    rx.date = DEFAULT_DATE;
    rx.time = 0;
    if (argc >= 5) {
        rx.date = parse_number(argv[3], 16, &ok3);
        rx.time = parse_number(argv[4], 16, &ok4);
    }
    rx.sub = good_name(argv[0]) ? -1 : in_dir_file(argv[0], rx.name);
    if ((rx.sub < 0 && !good_name(argv[0])) || !ok1 || !ok2 || !ok3 || !ok4)
        return CMD_USAGE;
    if (rx.sub >= 0 && rx.size > in_dir[rx.sub].max) {
        say("error: %s: %lu bytes; it takes at most %lu\n", rx.name, rx.size, in_dir[rx.sub].max);
        return CMD_OK;
    }
    rx.big = rx.size > STAGE_MAX;
    if (rx.stream.first)                /* a big one cancelled part way */
        fat_stream_cancel(&rx.stream);
    if (!ic705_dir && card_open()) {
        say("error: card: %s\n", card_info);
        return CMD_OK;
    }
    for (i = 0; rx.sub < 0 && argv[0][i]; i++)
        rx.name[i] = argv[0][i] >= 'a' && argv[0][i] <= 'z' ? argv[0][i] - 32 : argv[0][i];
    if (rx.sub < 0)
        rx.name[i] = 0;
    rx.limit = !rx.big ? 0 : same_text(rx.name, SDP_BOOT) ? BOOT_MAX :
               same_text(rx.name, SDP_APP) ? APP_MAX : 0;
    rx.to_card = 1;
    remote_event(REMOTE_PROGRESS, "Receiving %s, %lu bytes", rx.name, rx.size);
    receive_start(STAGE);
    return CMD_OK;
}

/* the program running now, from its link.ld: BOOT.BIN or APP.BIN */
extern char __image_start[], __bss_end[];

/* RAM code may use: not the hook's, not BOOT.BIN's, not the program
 * running now (APP.BIN's code and heap), not the stack */
static int ram_free(uint32_t a, uint32_t n)
{
    uint32_t e = a + n;

    if (e < a || a < APP_MIN || e > RAM_STACK)
        return 0;
    if (a < (uint32_t)__bss_end && e > (uint32_t)__image_start)
        return 0;
    return e <= APP_MAX || a >= BOOT_MAX;
}

int cmd_load(int argc, char **argv)
{
    int ok1, ok2, ok3;
    uint32_t a = parse_number(argv[0], 16, &ok1);

    rx.size = parse_number(argv[1], 10, &ok2);
    rx.crc = parse_number(argv[2], 16, &ok3);
    if (!ok1 || !ok2 || !ok3 || !rx.size)
        return CMD_USAGE;
    if (!ram_free(a, rx.size)) {
        say("error: %08lx..%08lx is not free RAM (%08lx..%08lx, %08lx..%08lx,"
            " not this program's %08lx..%08lx)\n", a, a + rx.size - 1,
            APP_MIN, APP_MAX - 1, BOOT_MAX, RAM_STACK - 1,
            (uint32_t)__image_start, (uint32_t)__bss_end - 1);
        return CMD_OK;
    }
    rx.name[0] = 0;
    rx.to_card = 0;
    rx.big = 0;
    receive_start((uint8_t *)a);
    return CMD_OK;
}

/* all of it has arrived */
static void receive_done(void)
{
    uint32_t crc = rx.big ? rx.run : crc32(rx.dest, rx.size);
    const char *why = 0;
    int r;

    rx.active = 0;
    if (rx.big) {
        if (crc != rx.crc) {
            fat_stream_cancel(&rx.stream);
            fail("%s CRC %08lx, expected %08lx", rx.name, crc, rx.crc);
        } else if (rx.why) {            /* nothing of it written */
            fail("%s: %s; not written", rx.name, rx.why);
        } else if (rx.limit && rx.image != rx.head.image_crc) {
            fat_stream_cancel(&rx.stream);
            fail("%s: image CRC wrong; not written", rx.name);
        } else if ((r = fat_stream_end(&rx.stream, ic705_dir, rx.name, rx.date, rx.time)) &&
                   r != E_NOTFREED) {
            fail("writing %s: %s", rx.name, error_name(r));
        } else {
            say("ok %s %lu bytes written\n", rx.name, rx.size);
            if (r)
                not_freed(rx.name);
            remote_event(REMOTE_DONE, "%s updated, %lu bytes", rx.name, rx.size);
        }
        return;
    }
    if (crc != rx.crc) {
        fail("%s CRC %08lx, expected %08lx", rx.to_card ? rx.name : "data", crc, rx.crc);
        return;
    }
    if (!rx.to_card) {
        say("ok %lu bytes at %08lx\n", rx.size, (uint32_t)rx.dest);
        return;
    }
    if (same_text(rx.name, SDP_BOOT))
        why = check_header(STAGE, rx.size, BOOT_MAX);
    else if (same_text(rx.name, SDP_APP))
        why = check_header(STAGE, rx.size, APP_MAX);
    if (why) {
        fail("%s: %s; not written", rx.name, why);
        return;
    }
    if (rx.sub >= 0) {                  /* SAT\TLE.TXT: its folder found, or made */
        uint32_t dir;

        if ((r = fat_mkdir(ic705_dir, in_dir[rx.sub].dir, rx.date, rx.time, &dir))) {
            fail("%s\\%s: %s; %s not written", SDP_OLD_PATH, in_dir[rx.sub].dir,
                 r == E_UNUSABLE ? "a file has that name" : error_name(r), rx.name);
            return;
        }
        r = fat_write(dir, in_dir[rx.sub].name, STAGE, rx.size, rx.date, rx.time);
    } else {
        r = fat_write(ic705_dir, rx.name, STAGE, rx.size, rx.date, rx.time);
    }
    if (r && r != E_NOTFREED) {
        fail("writing %s: %s", rx.name, error_name(r));
        return;
    }
    say("ok %s %lu bytes written\n", rx.name, rx.size);
    if (r)
        not_freed(rx.name);
    if (rx.sub >= 0) {                  /* sat_trk.c reads the files as the page opens */
        say("note: MENU > DIGITAL > SAT reads it the next time the page opens\n");
        remote_event(REMOTE_DONE, "%s updated, %lu bytes; reopen SAT to use it",
                     rx.name, rx.size);
        return;
    }
    remote_event(REMOTE_DONE, "%s updated, %lu bytes", rx.name, rx.size);
}

/* big: STAGE full, or the end: to the card */
static int piece_out(void)
{
    const uint8_t *image = STAGE;
    uint32_t n = rx.fill;
    int r;

    rx.run = crc32_more(rx.run, STAGE, rx.fill);
    if (rx.limit) {
        if (rx.got == rx.fill) {        /* the first piece (a MB): the header */
            rx.why = check_head(STAGE, rx.size, rx.limit);
            memcpy(&rx.head, STAGE, sizeof rx.head);
            image += 512;
            n -= 512;
        }
        rx.image = crc32_more(rx.image, image, n);
    }
    if (!rx.why && (r = fat_stream_add(&rx.stream, STAGE, rx.fill))) {
        rx.active = 0;
        fail("writing %s: %s", rx.name, error_name(r));
        return r;
    }
    rx.fill = 0;
    rx.last = ticks();                  /* writing is not the host's silence */
    return 0;
}

static void receive(void)
{
    uint32_t want = rx.size - rx.got;
    int k;

    if (rx.big && want > PIECE - rx.fill)
        want = PIECE - rx.fill;
    k = remote_read(rx.big ? STAGE + rx.fill : rx.dest + rx.got, want);
    if (k) {
        rx.got += k;
        rx.fill += k;
        rx.last = ticks();
        if (rx.big && (rx.fill == PIECE || rx.got >= rx.size) && piece_out()) {
            say(PROMPT);
            return;
        }
    } else if (ticks() - rx.last > GIVE_UP || !remote_open()) {
        rx.active = 0;
        if (rx.big)
            fat_stream_cancel(&rx.stream);
        fail("%lu of %lu bytes, then nothing", rx.got, rx.size);
        say(PROMPT);
        return;
    }
    if (rx.got >= rx.size) {
        receive_done();
        say(PROMPT);
    }
}

/* what the LCD shows, whoever drew it: little-endian RGB565, row by row
 * from the top left */
int cmd_shot(int argc, char **argv)
{
    uint32_t fb = GR2_BASE;

    if (!fb) {
        say("error: the LCD is off\n");
        return CMD_OK;
    }
    tx.p = (const uint8_t *)fb;
    tx.left = LCD_W * LCD_H * 2;
    tx.last = ticks();
    say("shot %u %u RGB565 %lu\n", LCD_W, LCD_H, tx.left);
    return CMD_OK;
}

static void send(void)
{
    int k = remote_send(tx.p, tx.left > 4096 ? 4096 : tx.left);

    if (k) {
        tx.p += k;
        tx.left -= k;
        tx.last = ticks();
    } else if (!remote_open() || ticks() - tx.last > GIVE_UP) {
        tx.left = 0;
    }
    if (!tx.left)
        say(PROMPT);
}

void transfer_poll(void)
{
    if (rx.active)
        receive();
    else if (tx.left)
        send();
}
