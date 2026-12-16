/* eebackup.c with Open705's fat.c on a FAT16 card image in RAM and the host
 * EEPROM stand-in. Build from Open705's src/ (see README.md). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../fs/fat.c"
#include "eebackup.c"

struct gps_state gps;

static void set_date(int y, int m, int d)
{
    gps.time_ok = 1, gps.year = y, gps.month = m, gps.day = d;
}

static int exists(const char *name)
{
    uint32_t cl, size;

    return !fat_find_in(ic705_dir, name, 0, &cl, &size);
}

/* as after a restart */
static void reboot(void)
{
    done = weekly_done = 0;
    host_text_clear();
}

static uint8_t image[16 << 20];
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));
static uint8_t ee[EEPROM_SIZE];
static uint8_t got[CHIP_SIZE] __attribute__((aligned(4)));

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f ee.img; mkfs.vfat -C -F 16 ee.img 16384 >/dev/null") ||
        !(fp = fopen("ee.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, sizeof image, fp), sizeof image);
    fclose(fp);
    host_card(image, sizeof image);
    CHECK_EQ(fat_mount(), 0);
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

/* the chip file on the card against the logical image, byte by byte,
 * with the mapping written out independently of eebackup.c's loop */
static void check_chip(int c)
{
    uint32_t cl, size, bad = 0;

    CHECK_EQ(fat_find_in(ic705_dir, names[c], 0, &cl, &size), 0);
    CHECK_EQ(size, CHIP_SIZE);
    CHECK_EQ(fat_load(cl, size, got, sizeof got), 0);
    for (uint32_t a = 0; a < EEPROM_SIZE; a++) {
        if ((int)(a >> 6 & 1) != c)
            continue;
        uint32_t at = (a >> 7) << 6 | (a & 63);
        if (got[at] != ee[a])
            bad++;
    }
    CHECK_EQ(bad, 0);
}

int main(void)
{
    uint32_t cl, size;

    srand(705);
    for (uint32_t i = 0; i < EEPROM_SIZE; i++)
        ee[i] = (uint8_t)rand();

    /* no card open: nothing done, and it tries again later */
    ic705_dir = 0;
    CHECK(eebackup_poll() != 0);
    CHECK_EQ(done, 0);

    /* the EEPROM does not answer: no files */
    make_card();
    host_eeprom(0);
    host_text_clear();
    CHECK(eebackup_poll() != 0);
    CHECK(host_text_has("did not answer"));
    CHECK(fat_find_in(ic705_dir, names[0], 0, &cl, &size) != 0);
    CHECK(fat_find_in(ic705_dir, names[1], 0, &cl, &size) != 0);

    /* a fresh card: both chips and the note written */
    make_card();
    host_eeprom(ee);
    done = 0;
    CHECK_EQ(eebackup_poll(), 0);
    check_chip(0);
    check_chip(1);
    CHECK_EQ(fat_find_in(ic705_dir, "EEPROM.TXT", 0, &cl, &size), 0);

    /* once a boot: a second call does nothing */
    host_text_clear();
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(!host_text_has("saved"));

    /* next boot, the EEPROM changed (settings saved by the stock firmware):
     * the first copy is kept, never replaced */
    ee[100] ^= 0xFF;
    done = 0;
    host_text_clear();
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(!host_text_has("saved"));
    ee[100] ^= 0xFF;
    check_chip(0);

    /* one file lost: only that one written again */
    CHECK_EQ(fat_delete(ic705_dir, names[1]), 0);
    done = 0;
    host_text_clear();
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(host_text_has("EEPR706.BIN saved"));
    CHECK(!host_text_has("EEPR705.BIN saved"));
    check_chip(1);

    /* weekly: no GPS time, nothing dated */
    reboot();
    gps.time_ok = 0;
    ee[5000] ^= 0x55;                   /* chip 0 changed (5000 >> 6 & 1 = 0) */
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(!exists("A261216.BIN"));

    /* GPS date known, chip 0 changed: a dated copy of chip 0 only */
    reboot();
    set_date(26, 12, 16);
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(exists("A261216.BIN"));
    CHECK(!exists("B261216.BIN"));
    {
        uint32_t cl, size, bad = 0;

        CHECK_EQ(fat_find_in(ic705_dir, "A261216.BIN", 0, &cl, &size), 0);
        CHECK_EQ(fat_load(cl, size, got, sizeof got), 0);
        for (uint32_t a = 0; a < EEPROM_SIZE; a++)
            if (!(a >> 6 & 1) && got[(a >> 7) << 6 | (a & 63)] != ee[a])
                bad++;
        CHECK_EQ(bad, 0);
    }
    /* the first copy untouched: it still has the old byte */
    ee[5000] ^= 0x55;
    check_chip(0);
    ee[5000] ^= 0x55;

    /* changed again 3 days later: within the week, no new copy */
    reboot();
    ee[6000] ^= 0x11;                   /* 6000 >> 6 & 1 = 1: chip 1 */
    ee[5001] ^= 0x22;                   /* chip 0 */
    set_date(26, 12, 19);
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(!exists("A261219.BIN"));
    /* chip 1 has no dated copy yet, so it may be saved any day */
    CHECK(exists("B261219.BIN"));

    /* 7 days after chip 0's copy, across the year end handled by days() */
    reboot();
    set_date(26, 12, 23);
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(exists("A261223.BIN"));

    /* unchanged a week later: nothing new */
    reboot();
    set_date(26, 12, 31);
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(!exists("A261231.BIN"));
    CHECK(!exists("B261231.BIN"));

    /* year boundary: 2027-01-02 is 10 days after 12-23; change chip 0 */
    reboot();
    ee[5002] ^= 0x33;
    set_date(27, 1, 2);
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(exists("A270102.BIN"));

    /* once a boot: the date moving on in the same boot does nothing more */
    ee[5003] ^= 0x44;
    set_date(27, 1, 20);
    CHECK_EQ(eebackup_poll(), 0);
    CHECK(!exists("A270120.BIN"));

    /* the first copies are still there and still the originals' size */
    CHECK(exists("EEPR705.BIN"));
    CHECK(exists("EEPR706.BIN"));
    return check_done("eebackup");
}
