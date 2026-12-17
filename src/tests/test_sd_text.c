/* sd_text.c: SET > SD Card's sizes, rates and its one writable file */
#include "host.h"
#include "lib.h"
#include "../app/sd_text.c"

static char t[32];

static const char *kb(uint32_t n)
{
    sd_text_kb(t, sizeof t, n);
    return t;
}

static const char *bytes(uint32_t n)
{
    sd_text_bytes(t, sizeof t, n);
    return t;
}

static const char *rate(uint32_t n, uint32_t ms)
{
    sd_text_rate(t, sizeof t, n, ms);
    return t;
}

int main(void)
{
    CHECK_STR(kb(0), "0 KB");
    CHECK_STR(kb(1023), "1023 KB");
    CHECK_STR(kb(1024), "1.0 MB");
    CHECK_STR(kb(1536), "1.5 MB");
    CHECK_STR(kb(1024 * 1024 - 1), "1023.9 MB");      /* cut, not rounded up */
    CHECK_STR(kb(1024 * 1024), "1.00 GB");
    CHECK_STR(kb(31166976), "29.72 GB");                /* a "32 GB" card */
    CHECK_STR(kb(0xFFFFFFFFu), "4095.99 GB");

    CHECK_STR(bytes(0), "0 B");
    CHECK_STR(bytes(812), "812 B");
    CHECK_STR(bytes(1024), "1 KB");
    CHECK_STR(bytes(1025), "2 KB");                     /* a part counted whole */
    CHECK_STR(bytes(2100000), "2.0 MB");
    CHECK_STR(bytes(0xFFFFFFFFu), "4.00 GB");

    CHECK_STR(rate(1024, 1000), "1.00 MB/s");
    CHECK_STR(rate(1024, 2000), "512 KB/s");
    CHECK_STR(rate(1024, 800), "1.25 MB/s");
    CHECK_STR(rate(1024, 0), "1000.00 MB/s");           /* under a tick: one */
    CHECK_STR(rate(0xFFFFFFFFu, 1000), "4194303.71 MB/s");   /* no overflow */

    CHECK_EQ(sd_text_kb_of(1000, 512), 500);
    CHECK_EQ(sd_text_kb_of(1000, 4096), 4000);
    CHECK_EQ(sd_text_kb_of(65536 * 1024, 32768), 0x80000000u);   /* 2 TB */
    CHECK_EQ(sd_text_kb_of(5, 0), 0);

    CHECK_EQ(sd_text_percent(0, 0), 0);
    CHECK_EQ(sd_text_percent(1, 3), 33);
    CHECK_EQ(sd_text_percent(7, 7), 100);
    CHECK_EQ(sd_text_percent(9, 7), 100);
    CHECK_EQ(sd_text_percent(0x80000000u, 0xFFFFFFFFu), 49);
    CHECK_EQ(sd_text_percent(0xFFFFFFFFu, 0xFFFFFFFFu), 100);
    CHECK_EQ(sd_text_percent(0xFFFFFFFEu, 0xFFFFFFFFu), 99);

    /* the page's own copy only; none of the others, the stock's or the
     * programs, in any case */
    CHECK(sd_text_writable("SETBAK.BIN"));
    CHECK(sd_text_writable("setbak.bin"));
    CHECK(!sd_text_writable("SETBAK.BI"));
    CHECK(!sd_text_writable("SETBAK.BINX"));
    CHECK(!sd_text_writable(""));
    for (int i = 0; i < SD_FILES; i++)
        CHECK_EQ(sd_text_writable(sd_files[i]), host_same(sd_files[i], SETTINGS_COPY));
    /* the page's files moved into \SHACKBOX\CONFIG: looked for there */
    {
        int moved = 0;

        for (int i = 0; i < SD_FILES; i++) {
            int f = sd_files_moved[i];

            moved += f >= 0;
            CHECK_EQ(f >= 0, host_same(sd_files[i], MEM_FILE) || host_same(sd_files[i], CALL_LOG_FILE) ||
                                 host_same(sd_files[i], LAYOUT_FILE));
            if (f >= 0)
                CHECK(host_same(sd_files[i], f == SDF_MEMORY ? MEM_FILE : f == SDF_CALLLOG ? CALL_LOG_FILE
                                                                                             : LAYOUT_FILE));
        }
        CHECK_EQ(moved, 3);
    }
    CHECK(!sd_text_writable("705E140.DAT"));
    return check_done("test_sd_text");
}
