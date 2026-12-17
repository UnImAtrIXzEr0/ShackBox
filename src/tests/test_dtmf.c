/* dtmf.c: the digits, a channel's code, DTMF.CSV's text both ways, and the
 * file on a FAT16 card image in RAM (as test_mpad.c) */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../fs/fat.c"
#include "../fs/sd_paths.c"
#include "fat_fail.h"
#include "../app/dtmf.c"

static uint8_t image[16 << 20];
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));
static dtmf_code got[DTMF_N];

static int has(const char *hay, const char *needle)
{
    for (; *hay; hay++) {
        int i = 0;

        while (needle[i] && hay[i] == needle[i])
            i++;
        if (!needle[i])
            return 1;
    }
    return 0;
}

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f dtmf.img; mkfs.vfat -C -F 16 dtmf.img 16384 >/dev/null") ||
        !(fp = fopen("dtmf.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, sizeof image, fp), sizeof image);
    fclose(fp);
    host_card(image, sizeof image);
    CHECK_EQ(fat_mount(), 0);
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

static void test_digits(void)
{
    char c[DTMF_LEN + 1];

    CHECK_EQ(dtmf_digit('0'), '0');
    CHECK_EQ(dtmf_digit('9'), '9');
    CHECK_EQ(dtmf_digit('A'), 'A');
    CHECK_EQ(dtmf_digit('d'), 'D');
    CHECK_EQ(dtmf_digit('*'), '*');
    CHECK_EQ(dtmf_digit('#'), '#');
    CHECK_EQ(dtmf_digit('E'), 0);
    CHECK_EQ(dtmf_digit('e'), 0);
    CHECK_EQ(dtmf_digit(' '), 0);
    CHECK_EQ(dtmf_digit(0), 0);
    CHECK_EQ(dtmf_digit(0xC3), 0);

    CHECK_EQ(dtmf_clean("12 3a*#", c), 6);
    CHECK_STR(c, "123A*#");
    CHECK_EQ(dtmf_clean("", c), 0);
    CHECK_STR(c, "");
    CHECK_EQ(dtmf_clean(0, c), 0);
    CHECK_EQ(dtmf_clean("12E", c), -1);
    CHECK_STR(c, "");
    CHECK_EQ(dtmf_clean("123456789012345678901234", c), 24);       /* the most */
    CHECK_EQ(dtmf_clean("1234567890123456789012345", c), -1);      /* one more */
    CHECK_STR(c, "");
}

static void test_channels(void)
{
    char c[DTMF_LEN + 1];
    uint32_t seq;

    for (int i = 0; i < DTMF_N; i++)
        CHECK_EQ(dtmf_set(i, ""), 1);
    seq = dtmf_seq();
    CHECK_EQ(dtmf_set(0, "123*"), 1);
    CHECK(dtmf_seq() != seq);
    seq = dtmf_seq();
    CHECK_EQ(dtmf_set(0, "123*"), 1);           /* the same: no change */
    CHECK_EQ(dtmf_seq(), seq);
    CHECK_EQ(dtmf_get(0, c), 1);
    CHECK_STR(c, "123*");
    CHECK_EQ(dtmf_set(15, "abcd"), 1);
    CHECK_EQ(dtmf_get(15, c), 1);
    CHECK_STR(c, "ABCD");
    CHECK_EQ(dtmf_set(16, "1"), 0);             /* no such channel */
    CHECK_EQ(dtmf_set(-1, "1"), 0);
    CHECK_EQ(dtmf_set(1, "12X"), 0);            /* not a code: left as it was */
    CHECK_EQ(dtmf_get(1, c), 1);
    CHECK_STR(c, "");
    CHECK_EQ(dtmf_get(16, c), 0);
    CHECK_STR(c, "");
    CHECK_EQ(dtmf_get(-5, c), 0);
}

static void test_parse(void)
{
    int bad = -1;
    int n = dtmf_parse("# a comment\r\n"
                       "CH,CODE\r\n"
                       "1,123*#\r\n"
                       " 5 , a0 b1 \n"                    /* spaces, case, LF only */
                       "16,0\r\n"
                       "\r\n"
                       "5,999\r\n"                        /* twice: the last */
                       "17,1\r\n"                         /* bad: no such channel */
                       "0,1\r\n"                          /* bad */
                       "x,1\r\n"                          /* bad: not a number */
                       "2,12E\r\n"                        /* bad: not a digit */
                       "3,1234567890123456789012345\r\n"  /* bad: too long */
                       "4\r\n"                            /* bad: no code */
                       "4,1,2\r\n"                        /* bad: a third field */
                       "0005,1\r\n",                      /* bad: 4 digits */
                       got, &bad);

    CHECK_EQ(n, 3);
    CHECK_EQ(bad, 8);
    CHECK_STR(got[0], "123*#");
    CHECK_STR(got[4], "999");
    CHECK_STR(got[15], "0");
    CHECK_STR(got[1], "");
    CHECK_STR(got[2], "");
    CHECK_EQ(dtmf_parse("", got, &bad), 0);
    CHECK_EQ(bad, 0);
    CHECK_EQ(dtmf_parse(0, got, &bad), 0);
    CHECK_EQ(dtmf_parse("1,12\r\n1,\r\n", got, 0), 0);  /* emptied again */
    /* a line far too long: skipped, the next still read */
    {
        static char t[400];
        int k = format(t, sizeof t, "1,");

        for (int i = 0; i < 300; i++)
            t[k++] = '1';
        format(t + k, sizeof t - k, "\r\n2,7\r\n");
        CHECK_EQ(dtmf_parse(t, got, &bad), 1);
        CHECK_EQ(bad, 1);
        CHECK_STR(got[1], "7");
    }
}

static void test_round_trip(void)
{
    static dtmf_code a[DTMF_N];
    static char t[DTMF_N * 40 + 512];
    int n;

    memset(a, 0, sizeof a);
    lib_memcpy(a[0], "123*#", 6);
    lib_memcpy(a[2], "ABCD", 5);
    n = dtmf_format(t, sizeof t, a);
    CHECK(n > 0);
    CHECK(has(t, "CH,CODE\r\n1,123*#\r\n3,ABCD\r\n"));
    CHECK(!has(t, "2,"));
    CHECK_EQ(dtmf_parse(t, got, 0), 2);
    CHECK(!memcmp(a, got, sizeof a));
    /* all sixteen, the longest: fits the file's buffer */
    for (int i = 0; i < DTMF_N; i++)
        lib_memcpy(a[i], "*#*#*#*#*#*#*#*#*#*#*#*#", DTMF_LEN + 1);
    CHECK(dtmf_format(dtmf_text, sizeof dtmf_text, a) > 0);
    CHECK_EQ(dtmf_parse(dtmf_text, got, 0), DTMF_N);
    CHECK(!memcmp(a, got, sizeof a));
    CHECK_EQ(dtmf_format(t, 200, a), -1);       /* too small: -1, not a cut file */
}

/* a change goes to the card a while after it, and comes back at a start */
static void test_card(void)
{
    char c[DTMF_LEN + 1];
    uint32_t cluster, size;

    make_card();
    for (int i = 0; i < DTMF_N; i++)
        dtmf_set(i, "");
    dtmf_card_read = dtmf_unsaved = 0;
    dtmf_load();                        /* no file yet */
    CHECK_EQ(fat_find_in(ic705_dir, DTMF_FILE, 0, &cluster, &size), E_NOFILE);
    dtmf_set(3, "0123456789");
    dtmf_set(9, "#*");
    dtmf_poll();                        /* too soon */
    CHECK(fat_find_in(ic705_dir, DTMF_FILE, 0, &cluster, &size) != 0);
    host_rtos_ticks += DTMF_SAVE_DELAY;
    dtmf_poll();
    CHECK_EQ(fat_find_in(ic705_dir, DTMF_FILE, 0, &cluster, &size), 0);

    memset(codes, 0, sizeof codes);     /* as after a restart */
    dtmf_card_read = 0;
    dtmf_load();
    CHECK_EQ(dtmf_get(3, c), 1);
    CHECK_STR(c, "0123456789");
    CHECK_EQ(dtmf_get(9, c), 1);
    CHECK_STR(c, "#*");

    dtmf_set(3, "");                    /* emptied: gone from the file */
    dtmf_flush();
    memset(codes, 0, sizeof codes);
    dtmf_load();
    CHECK_EQ(dtmf_get(3, c), 1);
    CHECK_STR(c, "");
    CHECK_EQ(dtmf_get(9, c), 1);
    CHECK_STR(c, "#*");

    /* a card error as the old file's clusters are given back: the file
     * is written, so not "again in a while" */
    dtmf_set(5, "55");
    CHECK(fail_freeing(ic705_dir, DTMF_FILE));
    host_text_clear();
    host_rtos_ticks += DTMF_SAVE_DELAY;
    dtmf_poll();
    CHECK(host_card_failed());
    CHECK(host_text_has("old space not freed; run a disk check"));
    CHECK(!host_text_has(DTMF_FILE));
    CHECK_EQ(dtmf_unsaved, 0);
    memset(codes, 0, sizeof codes);
    dtmf_load();
    CHECK_EQ(dtmf_get(5, c), 1);
    CHECK_STR(c, "55");
    host_card_fail_after(0, 0);
}

int main(void)
{
    test_digits();
    test_channels();
    test_parse();
    test_round_trip();
    test_card();
    return check_done("test_dtmf");
}
