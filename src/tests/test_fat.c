/* fat.c on card images in RAM, FAT16 and FAT32, made by mkfs.vfat and
 * checked by fsck.fat after the writes */
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../fs/fat.c"

#define DATE 0x5B87

static uint8_t *image;
static long image_size;

static int make_image(const char *file, const char *mkfs, int kbytes)
{
    char cmd[200];
    FILE *fp;

    format(cmd, sizeof cmd, "rm -f %s; %s %s %d >/dev/null", file, mkfs, file, kbytes);
    if (system(cmd))
        return 0;
    fp = fopen(file, "rb");
    if (!fp)
        return 0;
    fseek(fp, 0, SEEK_END);
    image_size = ftell(fp);
    rewind(fp);
    image = realloc(image, image_size);
    image_size = fread(image, 1, image_size, fp);
    fclose(fp);
    host_card(image, image_size);
    return 1;
}

/* the image back to its file, then fsck.fat on it: 1 if clean */
static int fsck(const char *file)
{
    char cmd[200];
    FILE *fp = fopen(file, "wb");

    fwrite(image, 1, image_size, fp);
    fclose(fp);
    format(cmd, sizeof cmd, "fsck.fat -n %s >fsck.out 2>&1 || { cat fsck.out; exit 1; }", file);
    return system(cmd) == 0;
}

static uint8_t data[300 * 1024] __attribute__((aligned(4)));
static uint8_t back[300 * 1024 + 512] __attribute__((aligned(4)));

static void fill(uint32_t n, unsigned seed)
{
    for (uint32_t i = 0; i < n; i++)
        data[i] = (uint8_t)(i * 7 + seed + (i >> 8));
}

/* @name in @dir has exactly data[0..n) */
static int holds_in(uint32_t dir, const char *name, uint32_t n)
{
    uint32_t cluster, size;

    if (fat_find_in(dir, name, 0, &cluster, &size) || size != n)
        return 0;
    if (fat_load(cluster, size, back, sizeof back))
        return 0;
    return memcmp(back, data, n) == 0;
}

/* \name has exactly data[0..n) */
static int holds(const char *name, uint32_t n)
{
    return holds_in(0, name, n);
}

static int listed;

static void count_entry(const char *name, uint32_t size, int is_dir, void *ctx)
{
    if (host_same(name, ctx))
        listed++;
}

/* the free clusters, counted 100 at a time */
static uint32_t free_now(void)
{
    uint32_t at = 2, free = 0, clusters, bytes;

    fat_size(&clusters, &bytes);
    for (int turns = 0; at < clusters + 2 && turns < 100000; turns++)
        if (fat_count_free(&at, 100, &free))
            return 0xFFFFFFFFu;
    return free;
}

/* a card error once @name's entry in @dir is written: as its old
 * clusters are given back (host_card_fail_after) */
static void fail_freeing(uint32_t dir, const char *name)
{
    char n83[11];
    uint32_t lba;
    int index, found;

    name83(name, n83);
    CHECK_EQ(dir_slot(dir, n83, &lba, &index, &found), 0);
    host_card_fail_after(lba, 1);
}

static uint32_t clusters_of(uint32_t n, uint32_t bytes)
{
    return (n + bytes - 1) / bytes;
}

static void test_volume(const char *file, const char *mkfs, int kbytes, const char *type)
{
    uint32_t cluster, size, clusters, bytes, free0;
    char name[13];
    int r = 0, n;

    if (!make_image(file, mkfs, kbytes)) {
        CHECK(!"mkfs.vfat made an image");
        return;
    }
    CHECK_EQ(fat_mount(), 0);
    CHECK_STR(fat_type(), type);
    CHECK_EQ(fat_find_in(0, "NONE.TXT", 0, &cluster, &size), E_NOFILE);

    /* the size mkfs made; all of it free but FAT32's root directory */
    fat_size(&clusters, &bytes);
    CHECK_EQ(bytes, v.spc * 512);
    CHECK_EQ(clusters, v.clusters);
    CHECK((uint64_t)clusters * bytes < (uint64_t)kbytes * 1024);
    CHECK((uint64_t)clusters * bytes > (uint64_t)kbytes * 1024 * 9 / 10);
    free0 = free_now();
    CHECK_EQ(free0, clusters - v.fat32);

    /* a new file, then one over several clusters */
    fill(1000, 1);
    CHECK_EQ(fat_write(0, "hello.txt", data, 1000, DATE, 0), 0);
    CHECK(holds("HELLO.TXT", 1000));
    fill(sizeof data, 2);
    CHECK_EQ(fat_write(0, "BIG.BIN", data, sizeof data, DATE, 0), 0);
    CHECK(holds("BIG.BIN", sizeof data));
    CHECK_EQ(free_now(), free0 - clusters_of(1000, bytes) - clusters_of(sizeof data, bytes));

    /* replaced: longer, then shorter; the old clusters go back */
    fill(5000, 3);
    CHECK_EQ(fat_write(0, "HELLO.TXT", data, 5000, DATE, 0), 0);
    CHECK(holds("HELLO.TXT", 5000));
    fill(10, 4);
    CHECK_EQ(fat_write(0, "HELLO.TXT", data, 10, DATE, 0), 0);
    CHECK(holds("HELLO.TXT", 10));
    CHECK_EQ(fat_find_in(0, "HELLO.TXT", 1, &cluster, &size), E_NOFILE);   /* not a directory */

    listed = 0;
    CHECK_EQ(fat_dir(0, count_entry, "HELLO.TXT"), 0);
    CHECK_EQ(listed, 1);
    CHECK(fsck(file));

    /* in parts (64 KB, 64 KB, the rest), as a big put writes; a file only
     * at the end, and a cancelled one leaves nothing behind */
    {
        struct fat_stream s = { 0, 0, 0 };

        fill(sizeof data, 5);
        CHECK_EQ(fat_stream_add(&s, data, 65536), 0);
        CHECK_EQ(fat_stream_add(&s, data + 65536, 65536), 0);
        CHECK_EQ(fat_find_in(0, "PARTS.BIN", 0, &cluster, &size), E_NOFILE);
        CHECK_EQ(fat_stream_add(&s, data + 131072, 70000), 0);
        CHECK_EQ(fat_stream_end(&s, 0, "PARTS.BIN", DATE, 0), 0);
        CHECK(holds("PARTS.BIN", 201072));
        free0 = free_now();
        CHECK_EQ(fat_stream_add(&s, data, 65536), 0);
        CHECK_EQ(free_now(), free0 - clusters_of(65536, bytes));
        fat_stream_cancel(&s);
        CHECK_EQ(free_now(), free0);    /* all given back */
        CHECK_EQ(s.first, 0);
        CHECK_EQ(fat_find_in(0, "GONE.BIN", 0, &cluster, &size), E_NOFILE);
        CHECK(fsck(file));
        fill(10, 4);                    /* HELLO.TXT's, for the checks below */
    }

    /* and again after mounting afresh */
    CHECK_EQ(fat_mount(), 0);
    CHECK(holds("HELLO.TXT", 10));

    /* a directory, one in it, and files in them; made again: the same one */
    {
        uint32_t d, d2, sub, again, f;

        free0 = free_now();
        CHECK_EQ(fat_mkdir(0, "IC-705", DATE, 0, &d), 0);
        CHECK(d >= 2);
        CHECK_EQ(free_now(), free0 - 1);
        CHECK_EQ(fat_find_in(0, "IC-705", 1, &f, &size), 0);
        CHECK_EQ(f, d);
        CHECK_EQ(fat_mkdir(0, "ic-705", DATE, 0, &again), 0);
        CHECK_EQ(again, d);
        CHECK_EQ(free_now(), free0 - 1);
        CHECK_EQ(fat_mkdir(d, "REC", DATE, 0, &sub), 0);
        CHECK(sub != d);
        CHECK_EQ(fat_write(sub, "REC00001.WAV", data, 10, DATE, 0), 0);
        CHECK_EQ(fat_find_in(sub, "REC00001.WAV", 0, &f, &size), 0);
        CHECK_EQ(size, 10);
        CHECK_EQ(fat_write(sub, "EMPTY.WAV", data, 0, DATE, 0), 0);    /* a name kept, no data */
        CHECK_EQ(fat_find_in(sub, "EMPTY.WAV", 0, &f, &size), 0);
        CHECK_EQ(size, 0);
        listed = 0;
        CHECK_EQ(fat_dir(sub, count_entry, "REC00001.WAV"), 0);
        CHECK_EQ(listed, 1);
        CHECK_EQ(fat_mkdir(0, "HELLO.TXT", DATE, 0, &d2), E_UNUSABLE);  /* a file's name */
        CHECK(holds("HELLO.TXT", 10));
        CHECK(fsck(file));
    }

    /* appended to: made, then grown in odd pieces over sector and
     * cluster ends (from an odd address too); an existing file grown;
     * a file whose size is a whole cluster; nothing broken */
    {
        uint32_t d, f, at = 0, pieces[] = { 1, 41, 470, 511, 512, 513, 1000, 3 * 512 + 7 };
        uint32_t free1;

        CHECK_EQ(fat_mkdir(0, "LOGS", DATE, 0, &d), 0);
        fill(sizeof data, 6);
        free0 = free_now();
        for (int round = 0; round < 6; round++)
            for (unsigned i = 0; i < sizeof pieces / sizeof pieces[0]; i++) {
                CHECK_EQ(fat_append(d, "20261216.CSV", data + at, pieces[i], DATE, 0), 0);
                at += pieces[i];
            }
        CHECK_EQ(fat_find_in(d, "20261216.CSV", 0, &f, &size), 0);
        CHECK_EQ(size, at);
        CHECK_EQ(fat_load(f, size, back, sizeof back), 0);
        CHECK(memcmp(back, data, at) == 0);
        CHECK_EQ(free_now(), free0 - clusters_of(at, bytes));
        CHECK_EQ(fat_append(d, "20261216.CSV", data, 0, DATE, 0), 0);       /* nothing: unchanged */
        CHECK_EQ(fat_find_in(d, "20261216.CSV", 0, &f, &size), 0);
        CHECK_EQ(size, at);
        CHECK_EQ(fat_append(d, "EMPTY.CSV", data, 0, DATE, 0), 0);          /* made, empty */
        CHECK_EQ(fat_find_in(d, "EMPTY.CSV", 0, &f, &size), 0);
        CHECK_EQ(size, 0);
        CHECK(fsck(file));

        /* a file written whole, a cluster long, then appended to (in LOGS:
         * FAT32's root here is one sector, kept for the full-directory check) */
        fill(sizeof data, 7);
        CHECK_EQ(fat_write(d, "WHOLE.BIN", data, bytes, DATE, 0), 0);
        free1 = free_now();
        CHECK_EQ(fat_append(d, "WHOLE.BIN", data + bytes, 5, DATE, 0), 0);
        CHECK(holds_in(d, "WHOLE.BIN", bytes + 5));
        CHECK_EQ(free_now(), free1 - 1);
        CHECK_EQ(fat_append(d, "WHOLE.BIN", data + bytes + 5, 2 * bytes, DATE, 0), 0);
        CHECK(holds_in(d, "WHOLE.BIN", 3 * bytes + 5));
        CHECK(fsck(file));

        /* renamed (a log's rotation): the data under the new name, the
         * old gone, no cluster moved or lost; refused onto a file there
         * already and from a file not there */
        free1 = free_now();
        CHECK_EQ(fat_rename(d, "WHOLE.BIN", "WHOLE1.BIN"), 0);
        CHECK_EQ(fat_find_in(d, "WHOLE.BIN", 0, &f, &size), E_NOFILE);
        CHECK(holds_in(d, "WHOLE1.BIN", 3 * bytes + 5));
        CHECK_EQ(free_now(), free1);
        CHECK_EQ(fat_rename(d, "WHOLE1.BIN", "EMPTY.CSV"), E_UNUSABLE);
        CHECK(holds_in(d, "WHOLE1.BIN", 3 * bytes + 5));
        CHECK_EQ(fat_rename(d, "NONE.BIN", "OTHER.BIN"), E_NOFILE);
        CHECK_EQ(fat_rename(d, "WHOLE1.BIN", "WHOLE.BIN"), 0);
        CHECK(fsck(file));

        /* and after mounting afresh */
        CHECK_EQ(fat_mount(), 0);
        CHECK(holds_in(d, "WHOLE.BIN", 3 * bytes + 5));
        fill(10, 4);                    /* HELLO.TXT's, for the checks below */
    }

    /* files until the directory is full: the error, and nothing broken */
    for (n = 0; n < 2000 && !(r = fat_write(0, (format(name, sizeof name, "F%d.DAT", n), name),
                                            data, 10, DATE, 0)); n++)
        ;
    CHECK_EQ(r, E_DIRFULL);
    CHECK(n > 10);
    CHECK(holds("HELLO.TXT", 10));
    CHECK(fsck(file));

    /* a card error as a replaced file's old clusters are given back: the
     * new file is there, E_NOTFREED, which fat_done() makes 0 with a W
     * line; the same for a delete (lost clusters after this: no fsck) */
    fill(3000, 5);
    CHECK_EQ(fat_delete(0, "F0.DAT"), 0);           /* room in the directory */
    CHECK_EQ(fat_write(0, "OLD.BIN", data, 3000, DATE, 0), 0);
    fill(20, 6);
    fail_freeing(0, "OLD.BIN");
    r = fat_write(0, "OLD.BIN", data, 20, DATE, 0);
    CHECK(host_card_failed());
    CHECK_EQ(r, E_NOTFREED);
    CHECK(holds("OLD.BIN", 20));
    host_text_clear();
    CHECK_EQ(fat_done(r), 0);
    CHECK(host_text_has("old space not freed; run a disk check"));
    host_text_clear();
    CHECK_EQ(fat_done(0), 0);
    CHECK_EQ(fat_done(E_CARD), E_CARD);
    CHECK_EQ(fat_done(E_NOFILE), E_NOFILE);
    CHECK(!host_text_has("disk check"));
    fail_freeing(0, "OLD.BIN");
    CHECK_EQ(fat_delete(0, "OLD.BIN"), E_NOTFREED);
    CHECK(host_card_failed());
    CHECK_EQ(fat_find_in(0, "OLD.BIN", 0, &cluster, &size), E_NOFILE);
    host_card_fail_after(0, 0);

    /* no old clusters (a new file, an empty one deleted): on FAT32 the
     * FSInfo sector is still written after the entry, and an error there
     * is E_NOTFREED as well, not a failure: the file is there (gone) */
    CHECK_EQ(fat_delete(0, "F1.DAT"), 0);
    fail_freeing(0, "NEW.BIN");
    r = fat_write(0, "NEW.BIN", data, 20, DATE, 0);
    CHECK_EQ(host_card_failed(), v.fat32);
    CHECK_EQ(r, v.fat32 ? E_NOTFREED : 0);
    CHECK(holds("NEW.BIN", 20));
    host_card_fail_after(0, 0);             /* FAT16: no write after the entry, none failed */
    CHECK_EQ(fat_write(0, "NEW.BIN", data, 0, DATE, 0), 0);
    fail_freeing(0, "NEW.BIN");
    r = fat_delete(0, "NEW.BIN");
    CHECK_EQ(host_card_failed(), v.fat32);
    CHECK_EQ(r, v.fat32 ? E_NOTFREED : 0);
    CHECK_EQ(fat_find_in(0, "NEW.BIN", 0, &cluster, &size), E_NOFILE);
    host_card_fail_after(0, 0);
}

int main(void)
{
    test_volume("card16.img", "mkfs.vfat -C -F 16", 32768, "FAT16");
    test_volume("card32.img", "mkfs.vfat -C -F 32 -s 1", 66000, "FAT32");
    return check_done("test_fat");
}
