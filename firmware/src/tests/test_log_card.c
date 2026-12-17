/* log_card.c with log.c and fat.c on a FAT16 card image in RAM: batches,
 * E and W lines at once, rotation, the previous run's lines at a power-on,
 * a card error, a full card, a slow card, a power cut mid-write */
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../lib/log.c"
#include "../fs/fat.c"
#undef LOG_TAG
#include "../lib/log_card.c"

#define CARD (16u << 20)
static uint8_t image[CARD] __attribute__((aligned(4)));
static uint8_t snap[CARD] __attribute__((aligned(4)));

/* the card: writes counted; failing from the @fail_at-th on (0: never);
 * each moving the clock on @write_ms; after @cut_at writes the image is
 * copied to snap[] as it is then (the power cut there); the write after
 * one to sector @fail_after failing, once (0: none; 0 again when it has) */
static int writes, fail_at, write_ms, cut_at, cut_done, fail_next;
static uint32_t fail_after;

int sd_read(uint32_t sector, uint32_t count, void *buffer)
{
    if (sector + count > CARD / 512)
        return E_CARD;
    memcpy(buffer, image + sector * 512, count * 512);
    return 0;
}

int sd_write(uint32_t sector, uint32_t count, const void *buffer)
{
    writes++;
    if (fail_at && writes >= fail_at)
        return E_CARD;
    if (fail_next) {
        fail_next = 0;
        fail_after = 0, fail_next = 0;
        return E_CARD;
    }
    if (fail_after && sector <= fail_after && sector + count > fail_after)
        fail_next = 1;
    if (sector + count > CARD / 512)
        return E_CARD;
    host_ticks += write_ms * TICKS_PER_MS;
    memcpy(image + sector * 512, buffer, count * 512);
    if (cut_at && writes == cut_at) {
        memcpy(snap, image, CARD);
        cut_done = 1;
    }
    return 0;
}

static void make_card(void)
{
    FILE *fp;

    if (system("rm -f lc.img; mkfs.vfat -C -F 16 lc.img 16384 >/dev/null") || !(fp = fopen("lc.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, CARD, fp), CARD);
    fclose(fp);
    cache_valid = 0;
    dirty = 0;
    CHECK_EQ(fat_mount(), 0);
    CHECK_EQ(fat_mkdir(0, "IC-705", DATE, 0, &ic705_dir), 0);
}

/* a new program (BOOT.BIN, APP.BIN): the card log's own state from zero,
 * the card mounted afresh */
static void new_program(void)
{
    memset(&c, 0, sizeof c);
    cache_valid = 0;
    dirty = 0;
    CHECK_EQ(fat_mount(), 0);
    CHECK_EQ(fat_find_in(0, "IC-705", 1, &ic705_dir, &(uint32_t){ 0 }), 0);
}

static char file[LOG_CARD_FILE_MAX + 8192] __attribute__((aligned(4)));

/* @name in \IC-705, NUL-ended in file[]: its size, -1 if it is not there */
static long read_file(const char *name)
{
    uint32_t cl, size;

    if (fat_find_in(ic705_dir, name, 0, &cl, &size) || size >= sizeof file)
        return -1;
    if (size && fat_load(cl, size, (uint8_t *)file, sizeof file))
        return -1;
    file[size] = 0;
    return size;
}

static int count(const char *text, const char *s)
{
    int n = 0;

    for (const char *p = text; *p; p++) {
        int i = 0;

        while (s[i] && p[i] == s[i])
            i++;
        if (!s[i])
            n++;
    }
    return n;
}

static const char *find(const char *text, const char *s)
{
    for (const char *p = text; *p; p++) {
        int i = 0;

        while (s[i] && p[i] == s[i])
            i++;
        if (!s[i])
            return p;
    }
    return "";
}

static void fresh_ring(void)
{
    LOG->magic = 0;
    log_init(1);
}

int main(void)
{
    long n;

    /* no card: nothing written, the card log still on */
    ic705_dir = 0;
    fresh_ring();
    memset(&c, 0, sizeof c);
    LOGI("no card yet");
    CHECK_EQ(log_card_poll(100000), 0);
    CHECK(log_card_on());

    /* batches: the first poll at once (BOOT.BIN's lines), then only
     * every LOG_CARD_EVERY_MS or LOG_CARD_BATCH bytes */
    make_card();
    fresh_ring();
    memset(&c, 0, sizeof c);
    LOGI("BOOT.BIN after power-on");
    CHECK_EQ(log_card_poll(1000), 1);
    CHECK_EQ(log_saved(), log_head());
    CHECK(read_file("LOG.TXT") > 0);
    CHECK_EQ(count(file, "BOOT.BIN after power-on\n"), 1);
    LOGI("an I line");
    writes = 0;
    CHECK_EQ(log_card_poll(2000), 0);   /* not due */
    CHECK_EQ(writes, 0);
    CHECK_EQ(log_card_poll(1000 + LOG_CARD_EVERY_MS), 1);
    read_file("LOG.TXT");
    CHECK_EQ(count(file, "an I line\n"), 1);
    for (int i = 0; log_head() - log_saved() < LOG_CARD_BATCH; i++)
        LOGD("debug line %d", i);
    CHECK_EQ(log_card_poll(1000 + LOG_CARD_EVERY_MS + 1), 1);  /* a batch's worth */
    CHECK_EQ(log_saved(), log_head());

    /* an E or W line: at the next poll, not more often than
     * LOG_CARD_URGENT_MS */
    {
        uint32_t t = 30000;

        LOGW("a warning");
        CHECK_EQ(log_card_poll(t), 1);
        read_file("LOG.TXT");
        CHECK_EQ(count(file, "a warning\n"), 1);
        LOGE("an error");
        CHECK_EQ(log_card_poll(t + 10), 0);
        CHECK_EQ(log_card_poll(t + LOG_CARD_URGENT_MS), 1);
        read_file("LOG.TXT");
        CHECK_EQ(count(file, "an error\n"), 1);
    }

    /* a secret never reaches the card */
    log_secret(0, "my-wifi-pass-123");
    LOGW("a line that would show my-wifi-pass-123");
    CHECK_EQ(log_card_save_all(1000), 0);
    read_file("LOG.TXT");
    CHECK_EQ(count(file, "my-wifi-pass"), 0);
    CHECK_EQ(count(file, "would show ****************\n"), 1);
    log_secret(0, 0);

    /* bytes that are not text: '.' on the card */
    LOGI("bell\a and esc\x1b end");
    CHECK_EQ(log_card_save_all(1000), 0);
    read_file("LOG.TXT");
    CHECK_EQ(count(file, "bell. and esc. end\n"), 1);

    /* the previous run's lines at a power-on: what had not reached the
     * card goes there first, what had is not written again */
    LOGI("saved before the hang");
    CHECK_EQ(log_card_save_all(1000), 0);
    LOGI("only in RAM at the hang");
    LOGI("the last line in RAM");
    log_init(1);                        /* BOOT.BIN cold, the ring still sound */
    LOGI("BOOT.BIN after power-on");
    new_program();
    CHECK_EQ(log_card_save_all(3000), 0);
    read_file("LOG.TXT");
    CHECK_EQ(count(file, "saved before the hang\n"), 1);
    CHECK_EQ(count(file, "only in RAM at the hang\n"), 1);
    CHECK_EQ(count(file, "the last line in RAM\n----- power-on"), 1);
    CHECK_EQ(count(file, "BOOT.BIN after power-on\n"), 2);

    /* a restart that keeps RAM (crash, watchdog): APP.BIN's last lines
     * written by BOOT.BIN, once */
    LOGE("hung: no remote task for 5 s");
    log_init(0);
    new_program();
    CHECK_EQ(log_card_save_all(3000), 0);
    read_file("LOG.TXT");
    CHECK_EQ(count(file, "hung: no remote task"), 1);

    /* lines overwritten in RAM before they reached the card: said so */
    for (int i = 0; i < 2000; i++)
        LOGI("filler line %04d to wrap the ring around once at least", i);
    CHECK(log_head() - log_saved() > LOG_SIZE);
    CHECK_EQ(log_card_save_all(10000), 0);
    read_file("LOG.TXT");
    CHECK_EQ(count(file, "bytes of the log were lost before they reached the card]\n"), 1);
    CHECK_EQ(count(file, "filler line 1999 "), 1);
    CHECK_EQ(log_saved(), log_head());

    /* rotation: LOG.TXT never past the limit, LOG1..LOG3 kept, the
     * oldest dropped, the lines in order across the files */
    {
        long sizes[LOG_CARD_FILES];
        int k = 0;

        for (int round = 0; round < (int)(6 * LOG_CARD_FILE_MAX / LOG_SIZE); round++) {
            for (int i = 0; i < 300; i++)
                LOGI("rotation line %06d, some words to make it longer", k++);
            CHECK_EQ(log_card_save_all(10000), 0);
        }
        for (int i = 0; i < LOG_CARD_FILES; i++) {
            sizes[i] = read_file(log_card_names[i]);
            CHECK(sizes[i] > 0 && sizes[i] <= (long)LOG_CARD_FILE_MAX);
        }
        CHECK_EQ(read_file("LOG4.TXT"), -1);
        /* LOG1's last line and LOG.TXT's first: one after the other */
        read_file("LOG1.TXT");
        {
            char *last = file + sizes[1] - 2;
            int a, b;

            while (last > file && last[-1] != '\n')
                last--;
            CHECK(sscanf(find(last, "rotation line "), "rotation line %d", &a) == 1);
            read_file("LOG.TXT");
            CHECK(sscanf(find(file, "rotation line "), "rotation line %d", &b) == 1);
            CHECK_EQ(b, a + 1);
        }
        CHECK_EQ(count(file, "rotation line 000000,"), 0);
    }

    /* a rotation whose delete of the oldest file meets a card error as
     * its clusters are given back: the file is gone, so rotated all the
     * same and the card log goes on (not stopped), the W line in it */
    {
        char n83[11];
        uint32_t lba;
        int index, found;

        name83(log_card_names[LOG_CARD_FILES - 1], n83);
        CHECK_EQ(dir_slot(ic705_dir, n83, &lba, &index, &found), 0);
        CHECK(found);
        c.size_known = 1, c.size = LOG_CARD_FILE_MAX - 10;     /* the next batch rotates */
        LOGI("the rotation not freed");
        fail_after = lba;
        log_card_save_all(10000);
        CHECK(!fail_after);                                     /* it failed */
        fail_after = 0, fail_next = 0;
        CHECK_EQ(c.stopped, 0);
        read_file("LOG.TXT");
        CHECK_EQ(count(file, "the rotation not freed\n"), 1);
        CHECK_EQ(count(file, "old space not freed; run a disk check"), 1);
        CHECK_EQ(read_file("LOG4.TXT"), -1);
    }

    /* a power cut at every write of one batch, with a rotation in it:
     * after each, LOG.TXT is readable and ends with a whole line (or is
     * not there yet, just rotated, with LOG1.TXT whole), and the batch is
     * there all or not at all */
    {
        static uint8_t base[CARD] __attribute__((aligned(4)));
        uint32_t line_at;
        int total, bad = 0, whole = 0;

        memcpy(base, image, CARD);
        line_at = log_head();
        LOGI("the batch cut by the power");
        for (int cut = 0;; cut++) {     /* 0: the whole batch, its writes counted */
            long m;

            memcpy(image, base, CARD);
            new_program();
            c.size_known = 1, c.size = LOG_CARD_FILE_MAX - 100;    /* the batch rotates */
            LOG->saved = line_at;
            writes = 0, cut_at = cut, cut_done = 0;
            CHECK_EQ(log_card_save_all(1000), 0);
            cut_at = 0;
            if (!cut) {
                total = writes;
                CHECK(total >= 2);
                continue;
            }
            CHECK(cut_done);
            memcpy(image, snap, CARD);  /* what the card held at the cut */
            new_program();
            m = read_file("LOG.TXT");
            if (m < 0) {
                long m1 = read_file("LOG1.TXT");

                if (m1 <= 0 || file[m1 - 1] != '\n')
                    bad++;
            } else if (m && file[m - 1] != '\n') {
                bad++;
            } else if (count(file, "the batch cut by the power\n") == 1) {
                whole++;
            }
            if (cut == total)
                break;
        }
        CHECK_EQ(bad, 0);
        CHECK(whole >= 1);
    }

    /* a card error: the card log stops (a W line in RAM says so), nothing
     * more is tried, everything else goes on */
    make_card();
    fresh_ring();
    memset(&c, 0, sizeof c);
    LOGI("before the error");
    CHECK_EQ(log_card_save_all(1000), 0);
    {
        uint32_t saved = log_saved();

        LOGW("this one meets a card error");
        writes = 0;
        fail_at = 1;
        CHECK_EQ(log_card_poll(50000), E_CARD);
        CHECK(!log_card_on());
        CHECK_EQ(log_saved(), saved);
        {
            char l[LOG_LINE_MAX];
            uint32_t at = saved;
            int seen = 0;

            while (log_read_line(&at, l, sizeof l))
                seen |= count(l, "the card log stopped") != 0;
            CHECK(seen);
        }
        fail_at = 0;
        writes = 0;
        LOGE("after the error");
        CHECK(log_card_poll(60000) <= 0);
        CHECK_EQ(log_card_save_all(1000), E_CARD);
        CHECK_EQ(writes, 0);            /* not tried again */
        new_program();
        CHECK(read_file("LOG.TXT") > 0);    /* what was written is still there */
        CHECK_EQ(count(file, "before the error\n"), 1);
    }

    /* a full card: stops the same way, LOG.TXT as it was */
    make_card();
    fresh_ring();
    memset(&c, 0, sizeof c);
    LOGI("on the card before it filled");
    CHECK_EQ(log_card_save_all(1000), 0);
    {
        static uint8_t big[1 << 20] __attribute__((aligned(4)));
        char name[16];
        int r = 0;

        /* files of 1 MiB, 64 KiB, 4 KiB, 512 bytes, each size until the
         * card has no room for one more: not a cluster left */
        for (uint32_t size = sizeof big, k = 0; size >= 512; size /= size > 4096 ? 16 : 8) {
            r = 0;
            for (int i = 0; i < 40 && !r; i++)
                r = fat_write(0, (format(name, sizeof name, "F%u.BIN", k++), name), big, size, DATE, 0);
            CHECK_EQ(r, E_FULL);
        }
        for (int i = 0; i < 200; i++)
            LOGI("a line for the full card %d", i);
        CHECK_EQ(log_card_save_all(1000), E_FULL);
        CHECK(!log_card_on());
        n = read_file("LOG.TXT");
        CHECK(n > 0 && file[n - 1] == '\n');
        CHECK_EQ(count(file, "on the card before it filled\n"), 1);
        CHECK_EQ(count(file, "a line for the full card"), 0);
    }

    /* a slow card: a write over LOG_CARD_TIMEOUT_MS stops the card log */
    make_card();
    fresh_ring();
    memset(&c, 0, sizeof c);
    LOGI("a slow card");
    write_ms = LOG_CARD_TIMEOUT_MS;
    CHECK_EQ(log_card_save_all(10000), E_TIMEOUT);
    CHECK(!log_card_on());
    CHECK_EQ(c.slow, 1);
    write_ms = 0;
    host_text_clear();
    log_card_info();
    CHECK(host_text_has("stopped"));

    /* BOOT.BIN's budget: no more than asked for, the rest later */
    make_card();
    fresh_ring();
    memset(&c, 0, sizeof c);
    for (int i = 0; i < 400; i++)
        LOGI("budget line %d with words in it", i);
    write_ms = 10;
    CHECK_EQ(log_card_save_all(30), 0);
    write_ms = 0;
    CHECK(log_saved() != log_head());
    CHECK(log_card_on());
    CHECK_EQ(log_card_save_all(10000), 0);
    CHECK_EQ(log_saved(), log_head());
    return check_done("test_log_card");
}
