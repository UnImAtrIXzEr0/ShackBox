/* A backup of the two settings/calibration EEPROMs (IC705 and IC706, 128 KB
 * each) to \IC-705 on the SD card, made at start when the card has none.
 *
 * MIT licence, W1BAW (ShackBox, on Open705). Read only: it uses Open705's
 * eeprom_read() (drivers/eeprom.c), which never writes the chips.
 *
 *   EEPR705.BIN, EEPR706.BIN   each chip's own bytes, in chip address order
 *                              (what a programmer writes back)
 *   EEPROM.TXT                 what was saved: sizes and CRC-32s
 *
 * The stock firmware's 256 KB space is 64-byte stripes, IC705 and IC706 in
 * turn: logical address A is chip (A >> 6) & 1, chip address
 * (A >> 7) << 6 | (A & 63) (eeprom.c). Each chip is read into RAM, then read
 * again and compared by CRC-32; only two equal reads are written. Files
 * already on the card are never replaced, so the first copy (taken before
 * anything else ran) is the one kept. Runs from the remote task, which owns
 * the card. */
#include "eebackup.h"
#include "eeprom.h"
#include "errors.h"
#include "fat.h"
#include "lib.h"
#include "remote.h"

#define CHIP_SIZE (EEPROM_SIZE / 2)
#define STRIPE    64
#define DATE      0x5B87                /* no clock yet: as settings.c */

static const char *const names[2] = { "EEPR705.BIN", "EEPR706.BIN" };
static uint8_t chip_buf[CHIP_SIZE] __attribute__((aligned(4)));
static int done;

/* chip @c's bytes into chip_buf; its CRC-32 in *crc; 0 or -1 */
static int read_chip(int c, uint32_t *crc)
{
    for (uint32_t at = 0; at < CHIP_SIZE; at += STRIPE) {
        uint32_t a = (at >> 6) << 7 | (uint32_t)c << 6;

        if (eeprom_read(a, chip_buf + at, STRIPE))
            return -1;
    }
    *crc = crc32(chip_buf, CHIP_SIZE);
    return 0;
}

/* chip @c read again, a stripe at a time, without touching chip_buf */
static int crc_again(int c, uint32_t *crc)
{
    uint8_t s[STRIPE];
    uint32_t r = 0;

    for (uint32_t at = 0; at < CHIP_SIZE; at += STRIPE) {
        uint32_t a = (at >> 6) << 7 | (uint32_t)c << 6;

        if (eeprom_read(a, s, STRIPE))
            return -1;
        r = crc32_more(r, s, STRIPE);
    }
    *crc = r;
    return 0;
}

int eebackup_poll(void)
{
    uint32_t cl, size, crc[2];
    int have = 0, r;
    char text[160] __attribute__((aligned(4)));

    if (done || !ic705_dir)
        return done ? 0 : E_NOFILE;
    done = 1;
    for (int c = 0; c < 2; c++)
        if (!fat_find_in(ic705_dir, names[c], 0, &cl, &size) && size == CHIP_SIZE)
            have |= 1 << c;
    for (int c = 0; c < 2; c++) {
        uint32_t again;

        if (have >> c & 1)
            continue;
        if (read_chip(c, &crc[c]) || crc_again(c, &again)) {
            say("EEPROM backup: the EEPROM did not answer, nothing saved\n");
            return E_NOFILE;
        }
        if (again != crc[c]) {
            say("EEPROM backup: two reads of %s differ, nothing saved\n", names[c]);
            return E_NOFILE;
        }
        if ((r = fat_write(ic705_dir, names[c], chip_buf, CHIP_SIZE, DATE, 0))) {
            say("EEPROM backup: %s not written (%d)\n", names[c], r);
            return r;
        }
        say("EEPROM backup: %s saved, CRC-32 %08lx\n", names[c], (unsigned long)crc[c]);
    }
    if (have == 0) {
        int n = format(text, sizeof text,
                       "IC-705 EEPROM backup (ShackBox)\r\n"
                       "EEPR705.BIN %lu bytes CRC-32 %08lx\r\n"
                       "EEPR706.BIN %lu bytes CRC-32 %08lx\r\n"
                       "Keep copies off the radio. Read only; never written to the chips.\r\n",
                       (unsigned long)CHIP_SIZE, (unsigned long)crc[0],
                       (unsigned long)CHIP_SIZE, (unsigned long)crc[1]);
        fat_write(ic705_dir, "EEPROM.TXT", (const uint8_t *)text, (uint32_t)n, DATE, 0);
    }
    return 0;
}
