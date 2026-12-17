/* navtex_rx.c on a FAT16 card image in RAM: a message heard is kept and
 * (AUTO SAVE) written to \IC-705\NAVTEX\B1B2B3B4.TXT, the folder made;
 * a name taken gets a letter; a repeat is counted, not kept; SAVE of one
 * saved says so; with no card nothing is tried again and again */
#include <stdio.h>
#include <stdlib.h>
#include "rtos.h"
#include "../fs/fat.c"
#include "../app/recfile.c"
#include "../app/navtex_msg.c"
#include "../app/navtex_rx.c"

struct gps_state gps;

static uint8_t image[16 << 20];
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));
static uint8_t got[8192];

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f nx.img; mkfs.vfat -C -F 16 nx.img 16384 >/dev/null") ||
        !(fp = fopen("nx.img", "rb"))) {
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

static void heard(const char *id, int repeat, const char *text)
{
    struct o705_navtex_msg m;

    memset(&m, 0, sizeof m);
    m.station = (uint8_t)id[0];
    m.subject = (uint8_t)id[1];
    m.serial = (uint8_t)((id[2] - '0') * 10 + id[3] - '0');
    m.complete = 1;
    m.repeat = (uint8_t)repeat;
    m.len = (uint16_t)strlen(text);
    m.errors = 1;
    navtex_rx_heard(&m, text, 518000);
}

/* the file @name in \IC-705\NAVTEX into got[], NUL-ended; its size, -1 none */
static int file(const char *name)
{
    uint32_t d, cl, size;

    if (fat_find_in(ic705_dir, NAVTEX_DIR, 1, &d, &size) || fat_find_in(d, name, 0, &cl, &size))
        return -1;
    CHECK_EQ(fat_load(cl, size, got, sizeof got - 1), 0);
    got[size] = 0;
    return (int)size;
}

static int has(const char *s)
{
    int n = (int)strlen(s);

    for (int i = 0; got[i]; i++)
        if (!memcmp(got + i, s, n))
            return 1;
    return 0;
}

int main(void)
{
    struct navtex_rx_status s;
    struct navtex_entry e;
    char text[64];
    int idx[NAVTEX_LIST];

    make_card();
    gps.time_ok = 1;
    gps.year = 2026;
    gps.month = 12;
    gps.day = 16;
    gps.hh = 13;
    gps.mm = 5;

    /* heard, kept, saved by AUTO SAVE (on at start) */
    heard("OA01", 0, "GALE WARNING\nNORTH SEA");
    navtex_rx_status(&s);
    CHECK_EQ(s.n, 1);
    CHECK(s.autosave);
    CHECK(s.busy);
    CHECK_EQ(navtex_rx_get(0, &e, text, sizeof text), 0);
    CHECK_STR(text, "GALE WARNING\nNORTH SEA");
    CHECK_EQ(e.station, 'O');
    CHECK_EQ(e.serial, 1);
    CHECK_EQ(e.saved, 0);
    navtex_rx_poll();
    CHECK(file("OA01.TXT") > 0);
    CHECK(has("ZCZC OA01\r\nGALE WARNING\r\nNORTH SEA\r\nNNNN\r\n"));
    CHECK(has("Received 2026-12-16 13:05 UTC on 518.0 kHz; 1 characters lost"));
    navtex_rx_get(0, &e, 0, 0);
    CHECK_EQ(e.saved, 1);
    CHECK_STR(e.name, "OA01.TXT");
    navtex_rx_status(&s);
    CHECK(!s.busy);
    CHECK_STR(s.note, "Saved OA01.TXT");

    /* a repeat: counted, not kept, not saved */
    heard("OA01", 1, "GALE WARNING\nNORTH SEA");
    navtex_rx_status(&s);
    CHECK_EQ(s.n, 1);
    CHECK_EQ(s.repeats, 1);

    /* the same id again (another day, not a repeat): a letter added */
    heard("OA01", 0, "NEW TEXT");
    navtex_rx_poll();
    CHECK(file("OA01A.TXT") > 0);
    CHECK(has("NEW TEXT"));
    CHECK(file("OA01.TXT") > 0);
    CHECK(has("GALE WARNING"));         /* the first left alone */

    /* SAVE of one saved: said so, nothing written */
    navtex_rx_get(0, &e, 0, 0);
    navtex_rx_save(e.id);
    navtex_rx_poll();
    navtex_rx_status(&s);
    CHECK_STR(s.note, "Saved already, as OA01.TXT");

    /* AUTO SAVE off: kept, not saved until SAVE */
    navtex_rx_autosave(0);
    heard("SE12", 0, "FORECAST");
    navtex_rx_poll();
    CHECK_EQ(file("SE12.TXT"), -1);
    navtex_rx_get(2, &e, 0, 0);
    navtex_rx_save(e.id);
    navtex_rx_poll();
    CHECK(file("SE12.TXT") > 0);

    /* AUTO SAVE back on: what comes from now, not what was kept */
    heard("SE13", 0, "FORECAST 2");
    navtex_rx_autosave(1);
    heard("SE14", 0, "FORECAST 3");
    navtex_rx_poll();
    CHECK_EQ(file("SE13.TXT"), -1);
    CHECK(file("SE14.TXT") > 0);

    /* the filter: S's E hidden, newest first */
    CHECK_EQ(navtex_rx_shown(1u << ('O' - 'A'), NAVTEX_ALL, idx), 2);
    CHECK_EQ(idx[0], 1);
    CHECK_EQ(idx[1], 0);

    /* no card: said once, AUTO SAVE does not try it again and again */
    ic705_dir = 0;
    heard("OA02", 0, "X");
    navtex_rx_poll();
    navtex_rx_status(&s);
    CHECK_EQ(s.error, E_NOCARD);
    CHECK(!s.busy);

    navtex_rx_clear();
    navtex_rx_status(&s);
    CHECK_EQ(s.n, 0);
    CHECK_EQ(navtex_rx_get(0, &e, text, sizeof text), -1);
    return check_done("navtex_rx");
}
