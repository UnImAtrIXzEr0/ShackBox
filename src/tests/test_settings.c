/* settings.c with fat.c on a FAT16 card image in RAM */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../fs/fat.c"
#include "../rtos/settings.c"
#include "passband.h"
#include "radio.h"
#include "../drivers/passband.c"
#include "../drivers/filpreset.c"

static uint8_t image[16 << 20];         /* mkfs.vfat writes it, 16 MB */
static uint8_t file[512] __attribute__((aligned(4)));
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f set.img; mkfs.vfat -C -F 16 set.img 16384 >/dev/null") ||
        !(fp = fopen("set.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, sizeof image, fp), sizeof image);
    fclose(fp);
    host_card(image, sizeof image);
    CHECK_EQ(fat_mount(), 0);

    /* \IC-705: a cluster of zeros made a directory (fat.c makes none) */
    CHECK(v.spc * 512 <= sizeof zeros);
    CHECK_EQ(fat_write(0, "IC-705", zeros, 512 * v.spc, 0x5B87, 0), 0);
    for (uint32_t i = 0; i < v.root_sectors * 512; i += 32) {
        uint8_t *e = image + v.root_lba * 512 + i;

        if (!memcmp(e, "IC-705     ", 11)) {
            e[11] = 0x10;
            e[28] = e[29] = e[30] = e[31] = 0;
        }
    }
    cache_valid = 0;
    CHECK_EQ(fat_find_in(0, "IC-705", 1, &cluster, &size), 0);
    ic705_dir = cluster;
}

/* as after a restart: nothing read, the defaults in RAM */
static void restart(void)
{
    static struct settings defaults;    /* settings.c's, as at the first call */
    static int kept;

    if (!kept) {
        defaults = now;
        kept = 1;
    }
    now = defaults;
    loaded = 0;
    from = -1;
    counts[0] = counts[1] = 0;
    dirty = 0;
    held = 0;
}

static uint32_t starts(void)
{
    struct settings s;

    settings_get(&s);
    return s.starts;
}

static const char *info(void)
{
    host_text_clear();
    settings_info();
    return host_text;
}

/* a settings file as some version might have written it */
static void put_file(const char *name, uint32_t count, const void *data, int n, int good)
{
    memcpy(file, good ? "IC705SET" : "IC705SEX", 8);
    put_le(file + 8, 1, 2);
    put_le(file + 10, n, 2);
    put_le(file + 12, count, 4);
    memcpy(file + HEADER, data, n);
    put_le(file + 16, crc32(file + HEADER, n), 4);
    CHECK_EQ(fat_write(ic705_dir, name, file, HEADER + n, 0x5B87, 0), 0);
}

static void test_no_card(void)
{
    restart();
    ic705_dir = 0;
    settings_load();
    CHECK_EQ(starts(), 0);
    CHECK_EQ(settings_save(), E_NOCARD);
    CHECK(host_same(info(), "settings: the defaults, not saved (card: not read)\n"));
}

static void test_in_turn(void)
{
    restart();
    settings_load();
    CHECK_EQ(starts(), 1);
    CHECK(host_same(info(), "settings: the defaults, no file yet; started 1 times\n"));

    for (int i = 1; i <= 4; i++) {      /* BIN, BAK, BIN, BAK */
        CHECK_EQ(settings_save(), 0);
        restart();
        settings_load();
        CHECK_EQ(from, (i - 1) % 2);
        CHECK_EQ(counts[from], i);
        CHECK_EQ(starts(), i + 1);
    }
    CHECK(host_same(info(), "settings: SETTINGS.BAK, saved 4 times, started 5 times\n"));
}

static void test_damaged(void)
{
    uint32_t s7 = 7, s9 = 9;

    put_file("SETTINGS.BIN", 20, &s7, 4, 1);
    put_file("SETTINGS.BAK", 21, &s9, 4, 1);
    restart();
    settings_load();
    CHECK_EQ(starts(), 10);             /* the higher count */

    put_file("SETTINGS.BAK", 22, &s9, 4, 0);   /* bad magic */
    restart();
    settings_load();
    CHECK_EQ(starts(), 8);

    put_file("SETTINGS.BAK", 23, &s9, 4, 1);
    file[HEADER] ^= 1;                  /* the data no longer fits its CRC */
    CHECK_EQ(fat_write(ic705_dir, "SETTINGS.BAK", file, HEADER + 4, 0x5B87, 0), 0);
    restart();
    settings_load();
    CHECK_EQ(starts(), 8);

    /* the next save goes over the bad one, the good one stays */
    CHECK_EQ(settings_save(), 0);
    CHECK_EQ(from, 1);
    CHECK_EQ(counts[1], 21);
    restart();
    settings_load();
    CHECK_EQ(starts(), 9);
}

static void test_layouts(void)
{
    /* a newer layout: one more field, whatever the size now */
    uint32_t longer[sizeof(struct settings) / 4 + 1] = { 30 };

    longer[sizeof longer / 4 - 1] = 99;
    CHECK(sizeof longer > sizeof(struct settings));
    put_file("SETTINGS.BIN", 40, longer, sizeof longer, 1);
    put_file("SETTINGS.BAK", 0, "", 0, 0);
    restart();
    settings_load();
    CHECK_EQ(starts(), 31);

    put_file("SETTINGS.BIN", 41, "", 0, 1);    /* an older one: no fields */
    restart();
    settings_load();
    CHECK_EQ(starts(), 1);              /* the default, counted */

    /* the layout before bt_af: 116 bytes, its padding 113..115 anything */
    {
        uint8_t old[116];
        struct settings s;

        CHECK_EQ((int)offsetof(struct settings, bt_af), 116);
        memset(old, 0, sizeof old);
        put_file("SETTINGS.BIN", 50, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.bt_af, 0x33);        /* stock's default, not the padding */
    }
    /* the layout before scope3d_plain: 272 bytes, its padding 270..271
     * anything; the 3D view's auto look, the default, stays */
    {
        uint8_t old[272];
        struct settings s;

        CHECK_EQ((int)offsetof(struct settings, scope3d_plain), 272);
        memset(old, 0xFF, sizeof old);
        put_file("SETTINGS.BIN", 60, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.scope3d_plain, 0);
    }
    /* the layout before tx_tot_min: 276 bytes, its padding 273..275
     * anything; the time-out timer keeps its default (0: 3 min) */
    {
        uint8_t old[276];
        struct settings s;

        CHECK_EQ((int)offsetof(struct settings, tx_tot_min), 276);
        memset(old, 0xFF, sizeof old);
        put_file("SETTINGS.BIN", 60, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.tx_tot_min, 0);
    }
    /* upstream's SET > My Station and RDS fields, after ours (settings.h):
     * where they are, and the layout before them, 280 bytes (277..279
     * padding, anything), leaves them not set, RDS on */
    CHECK_EQ((int)offsetof(struct settings, old_padding8), 277);
    CHECK_EQ((int)offsetof(struct settings, my_call), 280);
    CHECK_EQ((int)offsetof(struct settings, my_note), 289);
    CHECK_EQ((int)offsetof(struct settings, old_padding9), 294);
    CHECK_EQ((int)offsetof(struct settings, dmr_id), 296);
    CHECK_EQ((int)offsetof(struct settings, p25_id), 300);
    CHECK_EQ((int)offsetof(struct settings, nxdn_id), 304);
    CHECK_EQ((int)offsetof(struct settings, rds_off), 306);
    CHECK_EQ((int)offsetof(struct settings, old_padding10), 307);
    CHECK_EQ((int)offsetof(struct settings, splash_off), 308);
    CHECK_EQ((int)offsetof(struct settings, pad309), 309);
    CHECK_EQ((int)offsetof(struct settings, ft8_bg), 312);
    CHECK_EQ((int)offsetof(struct settings, pad313), 313);
    CHECK_EQ((int)offsetof(struct settings, rx_soft), 316);
    CHECK_EQ((int)offsetof(struct settings, pad317), 317);
    CHECK_EQ((int)offsetof(struct settings, fil_preset), 320);
    CHECK_EQ((int)offsetof(struct settings, fil_preset[5][2]), 337);
    CHECK_EQ((int)offsetof(struct settings, pbt), 338);
    CHECK_EQ((int)sizeof(struct settings), 344);
    {
        uint8_t old[280];
        struct settings s;

        memset(old, 0xFF, sizeof old);
        put_file("SETTINGS.BIN", 70, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.tx_tot_min, 0xFF);   /* ours, read from the file */
        CHECK_EQ(s.my_call[0], 0);
        CHECK_EQ(s.my_note[0], 0);
        CHECK_EQ((int)s.dmr_id, 0);
        CHECK_EQ((int)s.p25_id, 0);
        CHECK_EQ((int)s.nxdn_id, 0);
        CHECK_EQ(s.rds_off, 0);
    }
    /* the layout before splash_off: 308 bytes, its padding 307 anything;
     * the start screen stays on, the default */
    {
        uint8_t old[308];
        struct settings s;

        memset(old, 0xFF, sizeof old);
        put_file("SETTINGS.BIN", 80, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.rds_off, 0xFF);      /* ours, read from the file */
        CHECK_EQ(s.splash_off, 0);
        CHECK_EQ(s.pad309[0] | s.pad309[1] | s.pad309[2], 0);
        CHECK_EQ(s.ft8_bg, 0);
    }
    /* OFF saved and read back */
    {
        struct settings s;

        restart();
        settings_load();
        settings_get(&s);
        s.splash_off = 1;
        settings_set(&s);
        CHECK_EQ(settings_save(), 0);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.splash_off, 1);
    }
    /* the layout before ft8_bg: 312 bytes, splash_off its last field and
     * 309..311 padding (0 in the files that have it); FT8 in Background
     * stays OFF, the default */
    {
        uint8_t old[312];
        struct settings s;

        memset(old, 0xFF, sizeof old);
        old[309] = old[310] = old[311] = 0;
        put_file("SETTINGS.BIN", 90, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.splash_off, 0xFF);   /* ours, read from the file */
        CHECK_EQ(s.ft8_bg, 0);
        CHECK_EQ(s.pad313[0] | s.pad313[1] | s.pad313[2], 0);
    }
    /* ON saved and read back */
    {
        struct settings s;

        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.ft8_bg, 0);
        s.ft8_bg = 1;
        settings_set(&s);
        CHECK_EQ(settings_save(), 0);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.ft8_bg, 1);
    }
    /* the layout before rx_soft: 316 bytes, ft8_bg its last field and
     * 313..315 padding (0 in the files that have it); the filters stay
     * SHARP, the default */
    {
        uint8_t old[316];
        struct settings s;

        memset(old, 0xFF, sizeof old);
        old[313] = old[314] = old[315] = 0;
        put_file("SETTINGS.BIN", 100, old, sizeof old, 1);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.ft8_bg, 0xFF);       /* ours, read from the file */
        CHECK_EQ(s.rx_soft, 0);
        CHECK_EQ(s.pad317[0] | s.pad317[1] | s.pad317[2], 0);
    }
    /* SOFT saved and read back */
    {
        struct settings s;

        restart();
        settings_load();
        settings_get(&s);
        s.rx_soft = PASSBAND_SOFT_SSB | PASSBAND_SOFT_CW;
        settings_set(&s);
        CHECK_EQ(settings_save(), 0);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.rx_soft, PASSBAND_SOFT_SSB | PASSBAND_SOFT_CW);
    }
    /* the layout before fil_preset: 320 bytes, rx_soft its last field and
     * 317..319 padding; every FIL slot reads 0, the stock filter */
    {
        uint8_t old[320];
        struct settings s;

        memset(old, 0xFF, sizeof old);
        old[317] = old[318] = old[319] = 0;
        put_file("SETTINGS.BIN", 1000, old, sizeof old, 1);   /* newer than the save above */
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.rx_soft, 0xFF);      /* ours, read from the file */
        for (int m = 0; m < 6; m++)
            for (int f = 0; f < 3; f++)
                CHECK_EQ(s.fil_preset[m][f], 0);
        for (int i = 0; i < 6; i++)
            CHECK_EQ(s.pbt[i], 0);      /* no PBT shift */
    }
    /* FIL slots set, saved and read back */
    {
        struct settings s;

        restart();
        settings_load();
        settings_get(&s);
        s.fil_preset[RADIO_USB][0] = 7;         /* 4.5k */
        s.fil_preset[RADIO_CW][2] = 1;          /* 50 Hz */
        s.fil_preset[RADIO_AM][1] = 5;          /* +-6k */
        settings_set(&s);
        CHECK_EQ(settings_save(), 0);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.fil_preset[RADIO_USB][0], 7);
        CHECK_EQ(s.fil_preset[RADIO_CW][2], 1);
        CHECK_EQ(s.fil_preset[RADIO_AM][1], 5);
        CHECK_EQ(s.fil_preset[RADIO_LSB][0], 0);
        CHECK_EQ(filp_width(RADIO_USB, s.fil_preset[RADIO_USB][0] - 1), 4500);
        CHECK_EQ(filp_width(RADIO_CW, s.fil_preset[RADIO_CW][2] - 1), 50);
        CHECK(filp_slot_ok(RADIO_AM, s.fil_preset[RADIO_AM][1]));
    }
    /* PBT kept per mode, in 50 Hz steps, both ways */
    {
        struct settings s;

        restart();
        settings_load();
        settings_get(&s);
        s.pbt[RADIO_USB] = 150 / PASSBAND_SHIFT_STEP;
        s.pbt[RADIO_CW] = -PASSBAND_SHIFT_MAX / PASSBAND_SHIFT_STEP;
        settings_set(&s);
        CHECK_EQ(settings_save(), 0);
        restart();
        settings_load();
        settings_get(&s);
        CHECK_EQ(s.pbt[RADIO_USB] * PASSBAND_SHIFT_STEP, 150);
        CHECK_EQ(s.pbt[RADIO_CW] * PASSBAND_SHIFT_STEP, -1200);
        CHECK_EQ(s.pbt[RADIO_LSB], 0);
        CHECK(passband_shift_ok(s.pbt[RADIO_CW] * PASSBAND_SHIFT_STEP));
        /* a byte the dial cannot give reads as none (main.c) */
        CHECK(!passband_shift_ok(100 * PASSBAND_SHIFT_STEP));
        CHECK(!passband_shift_ok(-25 * PASSBAND_SHIFT_STEP));
    }
}

/* a change goes to the card SETTINGS_SAVE_DELAY_MS after the last one, once */
static void test_delayed_save(void)
{
    struct settings s;

    restart();
    settings_load();
    host_rtos_ticks = 1000;
    settings_poll();
    CHECK_EQ(from, -1);                 /* a start alone: no write */

    settings_get(&s);
    s.af = 40;
    s.rx_saved = 1;
    settings_set(&s);
    host_rtos_ticks = 1000 + SETTINGS_SAVE_DELAY_MS - 1;
    settings_poll();
    CHECK_EQ(from, -1);                 /* not yet */
    host_rtos_ticks++;
    settings_poll();
    CHECK_EQ(from, 0);
    CHECK_EQ(counts[0], 1);

    settings_set(&s);                   /* the same again: nothing to save */
    host_rtos_ticks += 2 * SETTINGS_SAVE_DELAY_MS;
    settings_poll();
    CHECK_EQ(counts[1], 0);

    restart();
    settings_load();
    settings_get(&s);
    CHECK_EQ(s.af, 40);
    CHECK_EQ(s.rx_saved, 1);
}

/* SETBAK.BIN: saved when asked, loaded back over later changes, which the
 * running program then cannot undo; a stranger's file of that name left */
static void test_copy(void)
{
    struct settings s;
    uint32_t cluster, size;

    restart();
    CHECK_EQ(settings_copy_save(), E_NOCARD);   /* the card not read yet */
    CHECK_EQ(settings_copy_load(), E_NOCARD);
    settings_load();
    CHECK_EQ(settings_copy_load(), E_NOFILE);
    settings_get(&s);
    s.af = 11;
    settings_set(&s);
    CHECK_EQ(settings_copy_save(), 0);
    CHECK_EQ(fat_find_in(ic705_dir, SETTINGS_COPY, 0, &cluster, &size), 0);
    CHECK_EQ(size, HEADER + sizeof s);

    s.af = 22;                          /* changed and saved after the copy */
    settings_set(&s);
    CHECK_EQ(settings_save(), 0);
    restart();
    settings_load();
    settings_get(&s);
    CHECK_EQ(s.af, 22);
    CHECK_EQ(s.starts, 2);
    CHECK_EQ(settings_held(), 0);

    CHECK_EQ(settings_copy_load(), 0);
    CHECK_EQ(settings_held(), 1);
    settings_get(&s);
    CHECK_EQ(s.af, 11);
    CHECK_EQ(s.starts, 2);              /* the card's count, not the copy's */
    s.af = 33;                          /* the running radio: not taken now */
    settings_set(&s);
    settings_get(&s);
    CHECK_EQ(s.af, 11);
    CHECK_EQ(settings_save(), 0);       /* switching off */
    restart();
    settings_load();
    settings_get(&s);
    CHECK_EQ(s.af, 11);                 /* the copy, at the next start */
    CHECK_EQ(s.starts, 3);

    /* SETBAK.BIN that is not a settings file: neither read nor written */
    memset(file, 'x', 100);
    CHECK_EQ(fat_write(ic705_dir, SETTINGS_COPY, file, 100, 0x5B87, 0), 0);
    CHECK_EQ(settings_copy_save(), E_UNUSABLE);
    CHECK_EQ(settings_copy_load(), E_UNUSABLE);
    CHECK_EQ(fat_find_in(ic705_dir, SETTINGS_COPY, 0, &cluster, &size), 0);
    CHECK_EQ(size, 100);
    CHECK_EQ(settings_held(), 0);
}

int main(void)
{
    make_card();
    test_no_card();
    make_card();
    test_in_turn();
    test_damaged();
    test_layouts();
    make_card();
    test_delayed_save();
    make_card();
    test_copy();
    return check_done("test_settings");
}
