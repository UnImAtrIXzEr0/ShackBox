/* sd_paths.c on card images in RAM, FAT16 and FAT32: at start \SHACKBOX
 * and its folders are made where missing, a second start writes nothing;
 * a kind's file is read from its new folder first, then its old place;
 * new files go to the new folder, or (no \SHACKBOX) to the old one, made
 * as before; both folders listed. A full card, a card that fails every
 * write, one that times out and a read-only card: the start returns at
 * once after the first failure with one W line, the folders not made
 * stay in the old places, and a card already set up needs no write. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "host.h"
#include "../fs/fat.c"
#include "../fs/sd_paths.c"

#define D 0x5B87

static uint8_t *image;
static long image_size;
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));
static uint8_t data[64 * 1024] __attribute__((aligned(4)));

/* ---- the card: host.c's, with writes that can fail (each one, or all
 * after the first @fail_after), and counted */
enum { W_OK, W_FAIL, W_TIMEOUT, W_PROTECT };
static int write_mode, writes, failed_writes;

int sd_read(uint32_t sector, uint32_t count, void *buffer)
{
    if (!image || (long)(sector + count) * 512 > image_size)
        return E_CARD;
    memcpy(buffer, image + sector * 512, count * 512);
    return 0;
}

int sd_write(uint32_t sector, uint32_t count, const void *buffer)
{
    if (!image || (long)(sector + count) * 512 > image_size)
        return E_CARD;
    writes++;
    if (write_mode != W_OK) {
        failed_writes++;
        return write_mode == W_TIMEOUT ? E_TIMEOUT : write_mode == W_PROTECT ? E_UNUSABLE : E_CARD;
    }
    memcpy(image + sector * 512, buffer, count * 512);
    return 0;
}

/* ---- the log: W lines counted, the last kept */
static int warn_lines;
static char last_warn[LOG_LINE_MAX];

void log_write(enum log_level level, const char *tag, const char *fmt, ...)
{
    va_list ap;

    if (level != LOG_WARN)
        return;
    warn_lines++;
    va_start(ap, fmt);
    vsnprintf(last_warn, sizeof last_warn, fmt, ap);
    va_end(ap);
}

static int has(const char *s)
{
    for (const char *p = last_warn; *p; p++) {
        int i = 0;

        while (s[i] && p[i] == s[i])
            i++;
        if (!s[i])
            return 1;
    }
    return 0;
}

/* a fresh card with \IC-705 on it, as card_open leaves it */
static void make_card(int fat32)
{
    uint32_t size;
    FILE *fp;

    image_size = fat32 ? 66000 << 10 : 16 << 20;
    image = realloc(image, image_size);
    if (system(fat32 ? "rm -f sdl.img; mkfs.vfat -C -F 32 -s 1 sdl.img 66000 >/dev/null" :
                       "rm -f sdl.img; mkfs.vfat -C -F 16 sdl.img 16384 >/dev/null") ||
        !(fp = fopen("sdl.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, image_size, fp), image_size);
    fclose(fp);
    write_mode = W_OK;
    cache_valid = 0;
    CHECK_EQ(fat_mount(), 0);
    CHECK_EQ(fat_mkdir(0, SDP_OLD_HOME, D, 0, &ic705_dir), 0);
    CHECK_EQ(fat_find_in(0, SDP_OLD_HOME, 1, &ic705_dir, &size), 0);
    warn_lines = 0;
    last_warn[0] = 0;
    ready = 0;                          /* a new start: sdp_start not run yet */
}

/* the image back to its file, then fsck.fat on it: 1 if clean */
static int fsck(void)
{
    FILE *fp = fopen("sdl.img", "wb");

    fwrite(image, 1, image_size, fp);
    fclose(fp);
    return system("fsck.fat -n sdl.img >fsck.out 2>&1 || { cat fsck.out; exit 1; }") == 0;
}

/* folder @a\@b (@b 0: just @a) in the root: its cluster, 0 if none */
static uint32_t folder(const char *a, const char *b, const char *c)
{
    uint32_t d, s;

    if (fat_find_in(0, a, 1, &d, &s) || (b && fat_find_in(d, b, 1, &d, &s)) ||
        (c && fat_find_in(d, c, 1, &d, &s)))
        return 0;
    return d;
}

/* @n bytes of @seed in file @name in @dir */
static void put(uint32_t dir, const char *name, uint32_t n, int seed)
{
    for (uint32_t i = 0; i < n; i++)
        data[i] = (uint8_t)(i * 3 + seed);
    CHECK_EQ(fat_write(dir, name, data, n, D, 0), 0);
}

/* every folder of the new tree there, sdp_ready says so */
static void all_made(void)
{
    static const char *const top[] = {
        SDP_D_MAPS, SDP_D_SPLASH, SDP_D_SSTV, SDP_D_RECORD, SDP_D_PICTURE, SDP_D_NAVTEX, SDP_D_BBS,
        SDP_D_ACARS, SDP_D_LOGS,
    };

    for (unsigned i = 0; i < sizeof top / sizeof top[0]; i++)
        CHECK(folder(SDP_NEW_HOME, top[i], 0) != 0);
    for (int k = 0; k < SDP_KINDS; k++)
        CHECK_EQ(sdp_ready(k), 1);
}

static void start(int fat32)
{
    uint8_t *copy;

    make_card(fat32);
    CHECK_EQ(sdp_start(), 0);
    all_made();
    CHECK_EQ(warn_lines, 0);
    CHECK(fsck());
    /* the next start: all there, nothing written */
    copy = malloc(image_size);
    memcpy(copy, image, image_size);
    writes = 0;
    CHECK_EQ(sdp_start(), 0);
    CHECK_EQ(writes, 0);
    CHECK(!memcmp(copy, image, image_size));
    free(copy);
    all_made();
    /* no card: nothing tried, nothing ready, nothing said (card_open did) */
    {
        uint32_t keep = ic705_dir, d, c, s;

        ic705_dir = 0;
        writes = 0;
        CHECK_EQ(sdp_start(), E_NOCARD);
        CHECK_EQ(writes, 0);
        CHECK_EQ(sdp_ready(SDP_SSTV), 0);
        CHECK_EQ(warn_lines, 0);
        CHECK_EQ(sdp_find(SDP_MAPS, WMAP_FILE, &d, &c, &s), E_NOCARD);
        CHECK_EQ(sdp_write_dir(SDP_SSTV, D, 0, &d), E_NOCARD);
        CHECK_EQ(sdp_each(SDP_SSTV, 0, 0), E_NOCARD);
        ic705_dir = keep;
    }
    CHECK_EQ(sdp_ready(-1), 0);
    CHECK_EQ(sdp_ready(SDP_KINDS), 0);
}

/* reads: the new folder first, then the old place */
static void reads(int fat32)
{
    uint32_t d, c, s, old_sstv, maps;

    make_card(fat32);
    /* an older card: WORLD.MAP and SPLASH.BMP in \IC-705, a picture in \IC-705\SSTV */
    put(ic705_dir, WMAP_FILE, 1000, 1);
    put(ic705_dir, SPLASH_NAME, 600, 2);
    CHECK_EQ(fat_mkdir(ic705_dir, SSTV_DIR, D, 0, &old_sstv), 0);
    put(old_sstv, "SSTV0001.BMP", 700, 3);
    /* before the start (or with no \SHACKBOX): the old places */
    CHECK_EQ(sdp_find(SDP_MAPS, WMAP_FILE, &d, &c, &s), 0);
    CHECK_EQ(d, ic705_dir);
    CHECK_EQ(s, 1000);
    CHECK_EQ(sdp_find(SDP_SSTV, "SSTV0001.BMP", &d, &c, &s), 0);
    CHECK_EQ(d, old_sstv);
    CHECK_EQ(sdp_start(), 0);
    /* after: the old files still found where they are, nothing moved */
    CHECK_EQ(sdp_find(SDP_MAPS, WMAP_FILE, &d, &c, &s), 0);
    CHECK_EQ(d, ic705_dir);
    CHECK_EQ(sdp_find(SDP_SPLASH, SPLASH_NAME, &d, &c, &s), 0);
    CHECK_EQ(d, ic705_dir);
    CHECK_EQ(s, 600);
    CHECK_EQ(sdp_find(SDP_SSTV, "SSTV0001.BMP", &d, &c, &s), 0);
    CHECK_EQ(d, old_sstv);
    CHECK_EQ(fat_find_in(ic705_dir, WMAP_FILE, 0, &c, &s), 0);
    /* one in the new folder wins */
    maps = folder(SDP_NEW_HOME, SDP_D_MAPS, 0);
    put(maps, WMAP_FILE, 2000, 4);
    CHECK_EQ(sdp_find(SDP_MAPS, WMAP_FILE, &d, &c, &s), 0);
    CHECK_EQ(d, maps);
    CHECK_EQ(s, 2000);
    /* none anywhere */
    CHECK_EQ(sdp_find(SDP_SSTV, "SSTV0002.BMP", &d, &c, &s), E_NOFILE);
    CHECK_EQ(sdp_find(SDP_SPLASH, "X.BMP", &d, &c, &s), E_NOFILE);
    CHECK_EQ(sdp_find(SDP_KINDS, WMAP_FILE, &d, &c, &s), E_UNUSABLE);
    CHECK(fsck());
}

static char seen[8][13];
static int n_seen;

static void each(const char *name, uint32_t size, int is_dir, void *ctx)
{
    if (!is_dir && n_seen < 8)
        format(seen[n_seen++], 13, "%s", name);
}

/* writes: to the new folder once it is there, else the old one, made as before */
static void writes_go_new(int fat32)
{
    uint32_t d, old_rec, c, s;
    char t[40];

    make_card(fat32);
    /* no \SHACKBOX yet (its start failed, or not run): \IC-705\REC made, as before */
    CHECK_EQ(sdp_write_dir(SDP_RECORD, D, 0, &d), 0);
    CHECK_EQ(fat_find_in(ic705_dir, REC_DIR, 1, &old_rec, &s), 0);
    CHECK_EQ(d, old_rec);
    put(old_rec, "REC00001.WAV", 100, 5);
    CHECK_EQ(sdp_write_dir(SDP_MAPS, D, 0, &d), 0);               /* \IC-705 itself */
    CHECK_EQ(d, ic705_dir);
    sdp_path(SDP_RECORD, SDP_AT_WRITE, t, sizeof t);
    CHECK_STR(t, "\\IC-705\\REC");
    CHECK_EQ(sdp_start(), 0);
    sdp_path(SDP_RECORD, SDP_AT_WRITE, t, sizeof t);
    CHECK_STR(t, "\\SHACKBOX\\RECORD");
    CHECK_EQ(sdp_write_dir(SDP_RECORD, D, 0, &d), 0);
    CHECK_EQ(d, folder(SDP_NEW_HOME, SDP_D_RECORD, 0));
    put(d, "REC00002.WAV", 100, 6);
    CHECK_EQ(sdp_write_dir(SDP_NAVTEX, D, 0, &d), 0);
    CHECK_EQ(d, folder(SDP_NEW_HOME, SDP_D_NAVTEX, 0));
    CHECK_EQ(fat_find_in(ic705_dir, NAVTEX_DIR, 1, &c, &s), E_NOFILE);    /* the old one not made */
    /* both listed, the new folder first */
    n_seen = 0;
    CHECK_EQ(sdp_each(SDP_RECORD, each, 0), 0);
    CHECK_EQ(n_seen, 2);
    CHECK_STR(seen[0], "REC00002.WAV");
    CHECK_STR(seen[1], "REC00001.WAV");
    CHECK_EQ(sdp_find(SDP_RECORD, "REC00001.WAV", &d, &c, &s), 0);
    CHECK_EQ(d, old_rec);
    /* a new folder empty, no old one: listed, nothing in it */
    n_seen = 0;
    CHECK_EQ(sdp_each(SDP_SSTV, each, 0), 0);
    CHECK_EQ(n_seen, 0);
    CHECK(fsck());
    /* the paths for the screen */
    sdp_path(SDP_BBS, SDP_AT_NEW, t, sizeof t);
    CHECK_STR(t, "\\SHACKBOX\\BBS");
    sdp_path(SDP_PICTURE, SDP_AT_OLD, t, sizeof t);
    CHECK_STR(t, "\\IC-705\\PICTURE");
    sdp_path(SDP_MAPS, SDP_AT_OLD, t, sizeof t);
    CHECK_STR(t, "\\IC-705");
    sdp_path(SDP_SSTV, SDP_AT_WRITE, t, sizeof t);
    CHECK_STR(t, "\\SHACKBOX\\SSTV");
    sdp_path(99, SDP_AT_NEW, t, sizeof t);
    CHECK_STR(t, "?");
}

/* the card fills while it makes \SHACKBOX\SPLASH: what was made is used,
 * the rest stays in the old places; one W line; the start goes on */
static void full_card(int fat32)
{
    uint32_t d, home, maps, old_sstv, s, c, at = 2, nfree = 0, clusters, cb, per;
    struct fat_stream st = { 0, 0, 0 };

    make_card(fat32);
    CHECK_EQ(fat_mkdir(ic705_dir, SSTV_DIR, D, 0, &old_sstv), 0);
    CHECK_EQ(fat_mkdir(0, SDP_NEW_HOME, D, 0, &home), 0);
    CHECK_EQ(fat_mkdir(home, SDP_D_MAPS, D, 0, &maps), 0);
    /* every free cluster taken by a stream never ended (a failed add
     * would give them back: exactly the free ones are added) */
    fat_size(&clusters, &cb);
    while (at <= clusters + 1)
        CHECK_EQ(fat_count_free(&at, 4096, &nfree), 0);
    per = sizeof zeros / cb;
    for (; nfree >= per; nfree -= per)
        CHECK_EQ(fat_stream_add(&st, zeros, per * cb), 0);
    for (; nfree; nfree--)
        CHECK_EQ(fat_stream_add(&st, zeros, cb), 0);
    {
        uint32_t c2;

        CHECK_EQ(alloc(0, &c2), E_FULL);    /* full */
    }
    writes = 0;
    CHECK_EQ(sdp_start(), E_FULL);
    CHECK_EQ(warn_lines, 1);
    CHECK(has("\\SHACKBOX\\SPLASH not made"));
    CHECK(has("stay in \\IC-705"));
    CHECK_EQ(sdp_ready(SDP_MAPS), 1);
    CHECK_EQ(sdp_ready(SDP_SPLASH), 0);
    CHECK_EQ(sdp_ready(SDP_BBS), 0);
    CHECK_EQ(writes, 0);                /* nothing written past the failure */
    /* SSTV's new files: the old folder */
    CHECK_EQ(sdp_write_dir(SDP_SSTV, D, 0, &d), 0);
    CHECK_EQ(d, old_sstv);
    CHECK_EQ(sdp_write_dir(SDP_MAPS, D, 0, &d), 0);
    CHECK_EQ(d, maps);
    CHECK_EQ(sdp_find(SDP_SPLASH, SPLASH_NAME, &d, &c, &s), E_NOFILE);
    /* no folder left anywhere: what the card says */
    CHECK_EQ(sdp_write_dir(SDP_RECORD, D, 0, &d), E_FULL);
    fat_stream_cancel(&st);
    CHECK(fsck());
}

/* a card that fails each write (an error, a time-out) or is write
 * protected: one try, one W line, the old places; nothing hangs */
static void failing_card(int fat32, int mode, int want)
{
    uint32_t d, s;

    make_card(fat32);
    write_mode = mode;
    writes = failed_writes = 0;
    CHECK_EQ(sdp_start(), want);
    CHECK_EQ(warn_lines, 1);
    CHECK(has("\\SHACKBOX not made"));
    CHECK(writes >= 1 && writes <= 2);  /* the first write failed; no more tried */
    for (int k = 0; k < SDP_KINDS; k++)
        CHECK_EQ(sdp_ready(k), 0);
    write_mode = W_OK;
    cache_valid = 0;                    /* what fat.c held of the failed write */
    CHECK_EQ(fat_find_in(0, SDP_NEW_HOME, 1, &d, &s), E_NOFILE);
    CHECK_EQ(sdp_write_dir(SDP_MAPS, D, 0, &d), 0);
    CHECK_EQ(d, ic705_dir);
}

/* a read-only card set up before: no write needed, all used */
static void read_only_ready(int fat32)
{
    make_card(fat32);
    CHECK_EQ(sdp_start(), 0);
    write_mode = W_PROTECT;
    writes = 0;
    CHECK_EQ(sdp_start(), 0);
    CHECK_EQ(writes, 0);
    CHECK_EQ(warn_lines, 0);
    all_made();
    write_mode = W_OK;
}

/* a file named SHACKBOX in the root: not a folder, so the old places */
static void file_in_the_way(void)
{
    uint32_t d, old, s;

    make_card(0);
    put(0, SDP_NEW_HOME, 10, 7);
    CHECK_EQ(sdp_start(), E_UNUSABLE);
    CHECK_EQ(warn_lines, 1);
    CHECK_EQ(sdp_write_dir(SDP_SSTV, D, 0, &d), 0);
    CHECK_EQ(fat_find_in(ic705_dir, SSTV_DIR, 1, &old, &s), 0);
    CHECK_EQ(d, old);
    CHECK(fsck());
}

int main(void)
{
    for (int fat32 = 0; fat32 < 2; fat32++) {
        start(fat32);
        reads(fat32);
        writes_go_new(fat32);
        full_card(fat32);
        failing_card(fat32, W_FAIL, E_CARD);
        failing_card(fat32, W_TIMEOUT, E_TIMEOUT);
        failing_card(fat32, W_PROTECT, E_UNUSABLE);
        read_only_ready(fat32);
    }
    file_in_the_way();
    free(image);
    return check_done("test_sd_layout");
}
