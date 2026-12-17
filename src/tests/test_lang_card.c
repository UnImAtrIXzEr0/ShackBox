/* lang_card.c with Open705's fat.c on a FAT16 card image in RAM: no file
 * takes no memory; a file takes heap memory of just the size it needs and
 * keeps it; no memory, a bad file or a card error leaves English, nothing
 * kept, and one W line */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "log.h"

/* the heap (heap_room.h), counted: blocks live, the last one's size; a
 * pvPortMalloc that fails (0) at call @fail_call; the card's reads fail
 * once the call @reads_fail_call has been made */
static int heap_live, heap_calls, fail_call, reads_fail_call, reads_fail;
static size_t heap_free = 512 * 1024, last_size;
static void *last_block;
static void *pvPortMalloc(size_t n)
{
    heap_calls++;
    if (heap_calls == reads_fail_call)
        reads_fail = 1;
    if (heap_calls == fail_call)
        return 0;
    heap_live++;
    last_size = n;
    return last_block = malloc(n);
}
static void vPortFree(void *p)
{
    if (p)
        heap_live--;
    free(p);
}
typedef struct {
    size_t xAvailableHeapSpaceInBytes, xSizeOfLargestFreeBlockInBytes;
} HeapStats_t;
static size_t xPortGetFreeHeapSize(void)
{
    return heap_free;
}
static void vPortGetHeapStats(HeapStats_t *s)
{
    s->xAvailableHeapSpaceInBytes = s->xSizeOfLargestFreeBlockInBytes = xPortGetFreeHeapSize();
}

#include "../fs/fat.c"
#include "../ui/lang.c"
#include "../ui/str_en.c"
#include "../app/lang_card.c"

/* the log: W lines counted */
static int warnings, infos;
void log_write(enum log_level level, const char *tag, const char *fmt, ...)
{
    va_list ap;

    (void)tag;
    warnings += level == LOG_WARN;
    infos += level == LOG_INFO;
    host_text_clear();
    va_start(ap, fmt);
    vformat(host_text, sizeof host_text, fmt, ap);
    va_end(ap);
}

static uint8_t image[16 << 20];

int sd_read(uint32_t sector, uint32_t count, void *buffer)
{
    if (reads_fail || (sector + count) * 512 > sizeof image)
        return E_CARD;
    memcpy(buffer, image + sector * 512, count * 512);
    return 0;
}

static uint8_t zeros[64 * 512] __attribute__((aligned(4)));

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    if (system("rm -f lang_card.img; mkfs.vfat -C -F 16 lang_card.img 16384 >/dev/null") ||
        !(fp = fopen("lang_card.img", "rb"))) {
        CHECK(!"mkfs.vfat made an image");
        exit(1);
    }
    CHECK_EQ(fread(image, 1, sizeof image, fp), sizeof image);
    fclose(fp);
    remove("lang_card.img");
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

static uint8_t file[64 * 1024] __attribute__((aligned(4)));

static void put(const char *text)
{
    uint32_t n = (uint32_t)strlen(text);

    memcpy(file, text, n);
    fat_delete(ic705_dir, LANG_CARD_NAME);
    CHECK_EQ(fat_write(ic705_dir, LANG_CARD_NAME, file, n, 0x5B87, 0), 0);
}

/* a clean start: English, the last translation's memory given back, the
 * counts at 0 */
static void reset(void)
{
    lang_forget();
    if (heap_live && last_block) {
        vPortFree(last_block);
        last_block = 0;
    }
    heap_live = heap_calls = fail_call = reads_fail_call = reads_fail = 0;
    warnings = infos = 0;
    last_size = 0;
    heap_free = 512 * 1024;
}

static int load(void)
{
    reset();
    return lang_card_load();
}

static const char good[] = "# a test\nLANG_NAME=Test\nMENU_TILE_SET=SETTE\nNO_SUCH=x\n";

int main(void)
{
    /* no card open: nothing read, no memory, nothing said */
    ic705_dir = 0;
    CHECK_EQ(load(), 0);
    CHECK_EQ(heap_calls, 0);
    CHECK_EQ(warnings + infos, 0);

    /* no file: the same */
    make_card();
    CHECK_EQ(load(), 0);
    CHECK_EQ(heap_calls, 0);
    CHECK_EQ(warnings + infos, 0);
    CHECK_STR(tr(STR_MENU_TILE_SET), "SET");

    /* a file: one block kept, just the size its text needs */
    put(good);
    CHECK_EQ(load(), 1);
    CHECK_EQ(heap_live, 1);
    CHECK_EQ(last_size, LANG_MEM(sizeof "Test" + sizeof "SETTE"));
    CHECK(last_size < 3 * 1024);
    CHECK_STR(tr(STR_MENU_TILE_SET), "SETTE");
    CHECK_STR(tr(STR_LANG_NAME), "Test");
    CHECK_EQ(warnings, 1);              /* NO_SUCH: one line skipped, said once */
    CHECK_EQ(infos, 0);
    CHECK(host_text_has("1 lines skipped") && host_text_has("line 4:"));
    CHECK(lang_active());
    put("LANG_NAME=Test\nMENU_TILE_SET=SETTE\n");
    CHECK_EQ(load(), 1);
    CHECK_EQ(warnings, 0);
    CHECK_EQ(infos, 1);

    /* no memory for the translation: English, nothing kept, one W */
    put(good);
    reset();
    fail_call = 4;                      /* the line, the clusters, the buffer, then its memory */
    CHECK_EQ(lang_card_load(), 0);
    CHECK_EQ(heap_calls, 4);
    CHECK_EQ(heap_live, 0);
    CHECK_EQ(warnings, 1);
    CHECK(host_text_has("no room in the heap"));
    CHECK(!lang_active());
    CHECK_STR(tr(STR_MENU_TILE_SET), "SET");

    /* no room in the heap at all: English, nothing taken, one W */
    reset();
    heap_free = 16 * 1024;              /* under heap_room's margin */
    CHECK_EQ(lang_card_load(), 0);
    CHECK_EQ(heap_calls, 0);
    CHECK_EQ(warnings, 1);
    CHECK(!lang_active());

    /* a file it will not use: counted only, no memory for it */
    put("LANG_NAME=x\nNOPE=1\nNOPE2=2\n");
    CHECK_EQ(load(), 0);
    CHECK_EQ(heap_live, 0);
    CHECK_EQ(heap_calls, 3);            /* the reading's three, given back */
    CHECK_EQ(warnings, 1);
    CHECK(host_text_has("more bad lines"));
    CHECK(!lang_active());

    /* the card failing while it is read into its memory: that memory
     * given back, English, one W */
    put(good);
    reset();
    reads_fail_call = 4;
    CHECK_EQ(lang_card_load(), 0);
    CHECK_EQ(heap_calls, 4);
    CHECK_EQ(heap_live, 0);
    CHECK_EQ(warnings, 1);
    CHECK(host_text_has("the card failed"));
    CHECK(!lang_active());
    CHECK_STR(tr(STR_MENU_TILE_SET), "SET");

    reset();
    return check_done("test_lang_card");
}
