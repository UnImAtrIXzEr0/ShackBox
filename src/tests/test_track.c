/* The GPS track logger (track_log.c, track_card.c) on a FAT16 card image
 * in RAM, with a stand-in for the library's track functions (its own
 * tests are shackbox-modes' crates/track): the settings' values; GPS
 * dates to UTC seconds against Python's calendar.timegm; a fix taken from
 * the GPS's fields; the interval; the text held in RAM and written about
 * once a minute, not at every point; the GPX file closed when the logger
 * turns off, at a change of format or interval, at switch-off, and, after
 * a power cut, at the next start; CSV; a long file closed and the next
 * begun; the next free number; no card; no room in the heap. Made-up
 * positions only. */
#include <stdio.h>
#include <stdlib.h>
#include "rtos.h"
#include "../fs/fat.c"
#include "../fs/sd_paths.c"
#include "../app/recfile.c"
#include "../app/page_mem.c"
#include "settings.h"
#include "gps.h"

struct gps_state gps;
static struct settings set;

void settings_get(struct settings *s)
{
    *s = set;
}

/* ---- the library's track functions, as their header says (a stand-in:
 * with min_dist 0 every later fix is kept; else one 25 m on, or 300 s) */
static int fake_min = -2, fake_inits;
static uint32_t fake_last_t;
static int32_t fake_last_lat;
static int fake_any;

void sbx_track_init(int min_dist_m, int max_gap_s, int turn_deg, int segment_gap_s)
{
    fake_min = min_dist_m;
    fake_inits++;
    fake_any = 0;
}

static int put_text(uint8_t *out, int cap, const char *t)
{
    int n = (int)strlen(t);

    if (n > cap)
        return -1;
    memcpy(out, t, (size_t)n);
    return n;
}

int sbx_track_begin(int gpx, const char *name, uint8_t *out, int cap)
{
    return put_text(out, cap, gpx ? "<?xml version=\"1.0\"?>\n<gpx>\n<trk><name>ShackBox track</name>\n<trkseg>\n"
                                  : "time_utc,lat,lon,alt_m,speed_kmh,course_deg\n");
}

int sbx_track_offer(uint32_t t, int32_t lat_e7, int32_t lon_e7, int has_alt, int32_t alt_dm, uint32_t speed_cms,
                    int course_cdeg, int gpx, uint8_t *out, int cap)
{
    char line[96];
    int32_t d = lat_e7 - fake_last_lat;

    if (fake_any && t <= fake_last_t)
        return 0;
    if (fake_any && fake_min != 0 && (d < 0 ? -d : d) < 2250 && t - fake_last_t < 300)
        return 0;
    fake_any = 1;
    fake_last_t = t;
    fake_last_lat = lat_e7;
    if (gpx)
        snprintf(line, sizeof line, "<trkpt lat=\"%d\" lon=\"%d\"><time>%u</time></trkpt>\n", (int)lat_e7,
                 (int)lon_e7, (unsigned)t);
    else
        snprintf(line, sizeof line, "%u,%d,%d\n", (unsigned)t, (int)lat_e7, (int)lon_e7);
    return put_text(out, cap, line);
}

int sbx_track_end(int gpx, uint8_t *out, int cap)
{
    return gpx ? put_text(out, cap, "</trkseg>\n</trk>\n</gpx>\n") : 0;
}

void sbx_track_counts(uint32_t *offered, uint32_t *kept)
{
}

#include "../app/track_log.c"
#include "../app/track_card.c"

static uint8_t image[16 << 20];
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));
static uint8_t got[1 << 20];

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f track.img; mkfs.vfat -C -F 16 track.img 16384 >/dev/null") || !(fp = fopen("track.img", "rb"))) {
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

/* \IC-705\TRACK\@name into got[], NUL-ended: its size, -1 none */
static int file(const char *name)
{
    uint32_t d, cl, size;

    if (fat_find_in(ic705_dir, TRACK_DIR, 1, &d, &size) || fat_find_in(d, name, 0, &cl, &size))
        return -1;
    if (size >= sizeof got)
        return -1;
    CHECK_EQ(fat_load(cl, size, got, sizeof got - 1), 0);
    got[size] = 0;
    return (int)size;
}

/* 1 if @s is in @h's first @hn bytes */
static int in_buf(const char *h, int hn, const char *s)
{
    int k = (int)strlen(s);

    for (int i = 0; i + k <= hn; i++)
        if (!memcmp(h + i, s, (size_t)k))
            return 1;
    return 0;
}

/* how many times @s is in got[] */
static int count(const char *s)
{
    int n = 0, k = (int)strlen(s), len = (int)strlen((const char *)got);

    for (int i = 0; i + k <= len; i++)
        if (!memcmp(got + i, s, (size_t)k)) {
            n++;
            i += k - 1;
        }
    return n;
}

static int ends_with(const char *s)
{
    size_t n = strlen((const char *)got), k = strlen(s);

    return n >= k && !memcmp(got + n - k, s, k);
}

/* ---- the GPS: a made-up drive north from 45.0 N, 75.0 W */
static uint32_t now, unix_now;

static void gps_at(uint32_t t, int32_t lat_e6)
{
    uint32_t sod = t % 86400, days = t / 86400;

    (void)days;
    gps.on = gps.fix = gps.time_ok = 1;
    gps.fix_type = 3;
    gps.year = 2026, gps.month = 12, gps.day = 17;  /* t within that day */
    gps.hh = (int)(sod / 3600), gps.mm = (int)(sod / 60 % 60), gps.ss = (int)(sod % 60);
    gps.lat_e6 = lat_e6;
    gps.lon_e6 = -75000000;
    gps.alt_dm = 1000;
    gps.speed_cms = 2000;
    gps.course_cdeg = 0;
    gps.rmc_ms += 1000;
}

/* @secs seconds of driving at 20 m/s (each second a fix), polls between */
static void drive(int secs)
{
    for (int i = 0; i < secs; i++) {
        unix_now++;
        now += 1000;
        gps_at(unix_now, gps.lat_e6 + 180);     /* about 20 m north */
        track_card_poll(now);
        track_card_poll(now + 500);             /* a second poll, no new fix */
    }
}

static void turn(int on, int iv, int fmt)
{
    set.track_on = (uint8_t)on;
    set.track_iv = (uint8_t)iv;
    set.track_fmt = (uint8_t)fmt;
    now += 2 * TRACK_SETTING_MS;         /* past the next reading of it */
    track_card_poll(now);
}

/* ------------------------------------------------------------ the logic */

static void test_settings_values(void)
{
    int iv = 0;
    static const int seen[] = { 1, 5, 10, 30, 60, 0 };

    for (int i = 0; i < 6; i++) {
        iv = track_next_interval(iv);
        CHECK_EQ(track_interval_of(iv), seen[i]);
    }
    CHECK_EQ(iv, 0);                                /* round to Auto */
    CHECK_EQ(track_interval_of(6), 0);              /* out of range: Auto */
    CHECK_EQ(track_interval_of(255), 0);
    CHECK_EQ(track_next_interval(200), 1);
    CHECK_EQ(track_on_of(1), 1);
    CHECK_EQ(track_on_of(0), 0);
    CHECK_EQ(track_on_of(0xFF), 0);                 /* a damaged byte: OFF */
    CHECK_EQ(track_gpx_of(0), 1);                   /* GPX the default */
    CHECK_EQ(track_gpx_of(1), 0);
    CHECK_EQ(track_gpx_of(0xFF), 1);
}

static void test_unix(void)
{
    /* calendar.timegm */
    CHECK_EQ(track_unix(2026, 12, 17, 0, 0, 0), 1797465600u);
    CHECK_EQ(track_unix(2024, 2, 29, 12, 34, 56), 1709210096u);
    CHECK_EQ(track_unix(2020, 1, 1, 0, 0, 0), 1577836800u);
    CHECK_EQ(track_unix(2099, 12, 31, 23, 59, 59), 4102444799u);
    /* each day one day on */
    for (int y = 2020; y < 2100; y += 7)
        for (int mo = 1; mo <= 12; mo++)
            CHECK_EQ(track_unix(y, mo, 2, 0, 0, 0) - track_unix(y, mo, 1, 0, 0, 0), 86400u);
    CHECK_EQ(track_unix(2023, 2, 29, 0, 0, 0), 0u);
    CHECK_EQ(track_unix(2019, 12, 31, 0, 0, 0), 0u);    /* before a satellite told it */
    CHECK_EQ(track_unix(2100, 1, 1, 0, 0, 0), 0u);
    CHECK_EQ(track_unix(2026, 13, 1, 0, 0, 0), 0u);
    CHECK_EQ(track_unix(2026, 4, 31, 0, 0, 0), 0u);
    CHECK_EQ(track_unix(2026, 1, 1, 24, 0, 0), 0u);
}

static void test_fix(void)
{
    struct track_gps g;
    struct track_fix f;

    memset(&g, 0, sizeof g);
    g.on = g.fix = g.time_ok = 1;
    g.year = 2026, g.month = 12, g.day = 17, g.hh = 1, g.mm = 2, g.ss = 3;
    g.lat_e6 = 45123456;
    g.lon_e6 = -75654321;
    g.alt_dm = 1234;
    g.fix_type = 3;
    g.speed_cms = 150;
    g.course_cdeg = 9000;
    CHECK_EQ(track_fix_of(&g, &f), 1);
    CHECK_EQ(f.t, 1797465600u + 3723u);
    CHECK_EQ(f.lat_e7, 451234560);
    CHECK_EQ(f.lon_e7, -756543210);
    CHECK_EQ(f.has_alt, 1);
    CHECK_EQ(f.alt_dm, 1234);
    CHECK_EQ(f.speed_cms, 150u);
    CHECK_EQ(f.course_cdeg, 9000);
    g.fix_type = 2;                                 /* a 2D fix: no altitude */
    g.course_cdeg = -1;
    CHECK_EQ(track_fix_of(&g, &f), 1);
    CHECK_EQ(f.has_alt, 0);
    CHECK_EQ(f.course_cdeg, -1);
    g.fix = 0;
    CHECK_EQ(track_fix_of(&g, &f), 0);              /* no position */
    g.fix = 1;
    g.time_ok = 0;
    CHECK_EQ(track_fix_of(&g, &f), 0);              /* no time */
    g.time_ok = 1;
    g.on = 0;
    CHECK_EQ(track_fix_of(&g, &f), 0);
    g.on = 1;
    g.lat_e6 = 91000000;
    CHECK_EQ(track_fix_of(&g, &f), 0);              /* off the globe */
}

static void test_run(void)
{
    static struct track_run r;
    struct track_fix f;
    int kept = 0;

    memset(&f, 0, sizeof f);
    f.course_cdeg = -1;
    /* every 5 s: of 20 fixes a second apart, the 1st, 6th, 11th, 16th */
    track_run_start(&r, 1, 5);
    CHECK_EQ(fake_min, 0);
    for (int i = 0; i < 20; i++) {
        f.t = 1797465600u + (uint32_t)i;
        f.lat_e7 = 450000000 + i * 10;
        kept += track_run_fix(&r, &f, 1000u * (uint32_t)i);
        kept += track_run_fix(&r, &f, 1000u * (uint32_t)i + 300);  /* the same second again */
    }
    CHECK_EQ(kept, 4);
    CHECK_EQ(r.points, 4u);
    CHECK(!memcmp(r.buf, "<?xml", 5));             /* the head first */
    CHECK_EQ(r.split, 0);
    /* not due until a minute after the first text, or TRACK_FLUSH_AT */
    CHECK_EQ(track_run_due(&r, 59999), 0);
    CHECK_EQ(track_run_due(&r, 60000), 1);
    track_run_written(&r);
    CHECK_EQ(r.len, 0);
    CHECK_EQ(track_run_due(&r, 999999), 0);         /* nothing waits */
    /* Auto: the library's choice */
    track_run_start(&r, 0, 0);
    CHECK_EQ(fake_min, -1);
    f.t = 1797465600u;
    CHECK_EQ(track_run_fix(&r, &f, 0), 1);
    CHECK(!memcmp(r.buf, "time_utc,", 9));         /* CSV's head line */
    f.t++;
    CHECK_EQ(track_run_fix(&r, &f, 1000), 0);       /* not moved */
    CHECK_EQ(track_run_end(&r), 0);                 /* CSV: no closing */
    CHECK_EQ(r.buf[r.len - 1], '\n');
    CHECK(!in_buf(r.buf, r.len, "</gpx>"));
    /* many points at once: due by size before the minute */
    track_run_start(&r, 1, 1);
    for (uint32_t i = 0; r.len < TRACK_FLUSH_AT; i++) {
        f.t = 1797465600u + i;
        CHECK_EQ(track_run_fix(&r, &f, 10), 1);
    }
    CHECK_EQ(track_run_due(&r, 11), 1);
    /* full: a point not taken is counted lost, never past the buffer */
    for (uint32_t i = 0; i < 100; i++) {
        f.t = 1797470000u + i;
        track_run_fix(&r, &f, 20);
    }
    CHECK(r.len <= TRACK_BUF - TRACK_TAIL);
    CHECK(r.lost > 0);
    CHECK_EQ(track_run_end(&r), 0);                 /* the closing tags still fit */
    CHECK(in_buf(r.buf, r.len, "</gpx>"));
    /* a long file: closed and the next begun in the same batch */
    track_run_start(&r, 1, 1);
    f.t = 1797465600u;
    CHECK_EQ(track_run_fix(&r, &f, 0), 1);
    r.file_bytes = TRACK_FILE_MAX;
    f.t++;
    CHECK_EQ(track_run_fix(&r, &f, 1000), 1);
    CHECK(r.split > 0);
    CHECK(!memcmp(r.buf + r.split - 1 - strlen("</gpx>\n"), "</gpx>\n", 7));  /* the old one closed */
    CHECK(!memcmp(r.buf + r.split - 1, "<?xml", 5));                          /* the new one's head */
    CHECK(r.file_bytes < 400);
    /* no file begun: nothing to close */
    track_run_start(&r, 1, 0);
    CHECK_EQ(track_run_end(&r), 0);
    CHECK_EQ(r.len, 0);
}

/* ------------------------------------------------------------ the card */

static void test_card(void)
{
    struct track_status s;
    size_t used0 = host_heap_used;
    int n;

    make_card();
    unix_now = 1797465600u + 3600;
    gps_at(unix_now, 45000000);
    /* OFF: nothing taken, nothing written */
    turn(0, 0, 0);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_OFF);
    CHECK_EQ(host_heap_used, used0);
    /* ON, GPX, every 5 s (a fix each second) */
    turn(1, 2, 0);
    CHECK_EQ(host_heap_used, used0 + sizeof(struct track_mem));
    drive(59);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_LOGGING);
    CHECK_EQ(s.points, 12u);                        /* seconds 1, 6, .. 56 */
    CHECK(s.waiting > 0);
    CHECK_EQ(file("TRK0001.GPX"), -1);              /* under a minute: nothing written yet */
    drive(2);
    CHECK(file("TRK0001.GPX") > 0);                 /* the minute: written in one go */
    CHECK_EQ(count("<trkpt"), 13);                  /* the first point and the minute after it */
    CHECK_EQ(count("<?xml"), 1);
    track_status(&s);
    CHECK_STR(s.name, "TRK0001.GPX");
    CHECK_EQ(s.error, 0);
    CHECK_EQ(s.waiting, 0u);
    CHECK(!ends_with("</gpx>\n"));                  /* still open */
    /* OFF: the rest written, the file closed, the block back */
    drive(5);
    turn(0, 2, 0);
    CHECK(file("TRK0001.GPX") > 0);
    CHECK_EQ(count("<trkpt"), 14);                  /* 13 + second 66 */
    CHECK(ends_with("</trkseg>\n</trk>\n</gpx>\n"));
    CHECK_EQ(host_heap_used, used0);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_OFF);
    /* ON again: a new file, the next number */
    turn(1, 1, 0);
    drive(3);
    turn(0, 1, 0);
    CHECK(file("TRK0002.GPX") > 0);
    CHECK_EQ(count("<trkpt"), 3);
    CHECK(ends_with("</gpx>\n"));
    /* CSV: its head line and a line a point, nothing to close */
    turn(1, 1, 1);
    drive(4);
    turn(0, 1, 1);
    CHECK(file("TRK0003.CSV") > 0);
    CHECK(!memcmp((const char *)got, "time_utc,lat,lon", 16));
    CHECK_EQ(count("\n"), 5);
    /* a change of interval while ON: the file closed, a new one */
    turn(1, 1, 0);
    drive(2);
    turn(1, 2, 0);
    drive(10);
    turn(0, 2, 0);
    CHECK(file("TRK0004.GPX") > 0);
    CHECK_EQ(count("<trkpt"), 2);
    CHECK(ends_with("</gpx>\n"));
    CHECK(file("TRK0005.GPX") > 0);
    CHECK_EQ(count("<trkpt"), 2);                   /* every 5 s of 10 */
    /* switch-off: what waits written and the file closed */
    turn(1, 1, 0);
    drive(3);
    track_card_flush();
    CHECK(file("TRK0006.GPX") > 0);
    CHECK_EQ(count("<trkpt"), 3);
    CHECK(ends_with("</gpx>\n"));
    turn(0, 1, 0);
    CHECK_EQ(host_heap_used, used0);
    n = file("TRK0006.GPX");
    CHECK_EQ(count("</gpx>"), 1);                   /* not closed twice */
    (void)n;
}

/* a power cut: the newest GPX file was left without its closing tags; the
 * next run closes it before its own file. A closed one, or a CSV, is left
 * as it is. */
static void test_power_cut(void)
{
    static const char open_gpx[] = "<?xml version=\"1.0\"?>\n<gpx>\n<trk><name>ShackBox track</name>\n<trkseg>\n"
                                   "<trkpt lat=\"450000000\" lon=\"-750000000\"><time>1</time></trkpt>\n";
    uint32_t d;
    int n;

    make_card();
    CHECK_EQ(fat_mkdir(ic705_dir, TRACK_DIR, 0x5B87, 0, &d), 0);
    CHECK_EQ(fat_append(d, "TRK0007.GPX", (const uint8_t *)open_gpx, sizeof open_gpx - 1, 0x5B87, 0), 0);
    CHECK_EQ(fat_append(d, "TRK0003.GPX", (const uint8_t *)open_gpx, sizeof open_gpx - 1, 0x5B87, 0), 0);
    gps_at(unix_now, 45000000);
    turn(1, 1, 0);
    drive(2);
    turn(0, 1, 0);
    CHECK((n = file("TRK0007.GPX")) > 0);
    CHECK(ends_with("<trkpt lat=\"450000000\" lon=\"-750000000\"><time>1</time></trkpt>\n</trkseg>\n</trk>\n</gpx>\n"));
    CHECK_EQ(count("</gpx>"), 1);
    CHECK(file("TRK0003.GPX") > 0);                 /* an older one: not the newest, not touched */
    CHECK(!ends_with("</gpx>\n"));
    CHECK(file("TRK0008.GPX") > 0);                 /* the new run: the next number */
    CHECK_EQ(count("<trkpt"), 2);
    /* again: TRK0008 is closed, nothing added to it */
    n = file("TRK0008.GPX");
    turn(1, 1, 0);
    drive(1);
    turn(0, 1, 0);
    CHECK_EQ(file("TRK0008.GPX"), n);
    CHECK(file("TRK0009.GPX") > 0);
    /* the newest a CSV left as it is (it needs no closing) */
    turn(1, 1, 1);
    drive(1);
    turn(0, 1, 1);
    n = file("TRK0010.CSV");
    CHECK(n > 0);
    turn(1, 1, 0);
    drive(1);
    turn(0, 1, 0);
    CHECK_EQ(file("TRK0010.CSV"), n);
    CHECK(file("TRK0011.GPX") > 0);
}

static void test_no_card_no_room(void)
{
    struct track_status s;
    size_t used0;

    make_card();
    used0 = host_heap_used;
    ic705_dir = 0;
    turn(1, 1, 0);
    drive(2);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_NO_CARD);
    CHECK_EQ(host_heap_used, used0);                /* nothing taken without a card */
    turn(0, 1, 0);
    make_card();
    /* the GPS off: said so, nothing kept */
    turn(1, 1, 0);
    gps.on = 0;
    now += 1000;
    gps.rmc_ms += 1000;
    track_card_poll(now);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_GPS_OFF);
    CHECK_EQ(s.points, 0u);
    /* no fix yet */
    gps.on = 1;
    gps.fix = 0;
    now += 1000;
    gps.rmc_ms += 1000;
    track_card_poll(now);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_NO_FIX);
    turn(0, 1, 0);
    CHECK_EQ(host_heap_used, used0);
    /* no room in the heap: refused, the hook never reached, not asked
     * again until turned OFF and ON */
    host_heap_largest = sizeof(struct track_mem) - 1;
    turn(1, 1, 0);
    drive(2);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_NO_ROOM);
    CHECK_EQ(host_heap_full, 0);
    CHECK_EQ(host_heap_used, used0);
    host_heap_largest = (size_t)-1;
    drive(2);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_NO_ROOM);               /* not asked again by itself */
    turn(0, 1, 0);
    turn(1, 1, 0);
    drive(1);
    track_status(&s);
    CHECK_EQ(s.state, TRACK_LOGGING);
    turn(0, 1, 0);
    CHECK_EQ(host_heap_used, used0);
}

int main(void)
{
    test_settings_values();
    test_unix();
    test_fix();
    test_run();
    test_card();
    test_power_cut();
    test_no_card_no_room();
    return check_done("test_track");
}
