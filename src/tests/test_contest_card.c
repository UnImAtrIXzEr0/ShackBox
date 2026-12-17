/* contest_card.c with fat.c and sd_paths.c on a FAT16 card image in RAM:
 *
 * - the page's book from the heap only while the page is open, refused
 *   without a crash when there is no room, given back when the page
 *   closes, also while the journal is still being read;
 * - the journal only ever appended, a line at a time; read back after a
 *   restart (the card mounted afresh, the module's state from zero);
 * - a power cut part way through a line: that line skipped, the lines
 *   before it read, the next line starting on a line of its own and read
 *   too; the same after a card error mid-line (the line kept, written
 *   again once the card answers);
 * - no card, a journal too big to read, a card read error: no crash, the
 *   page told, nothing appended to what was not read;
 * - NEW: the journal kept as CONT0001.TXT, then CONT0002.TXT, renamed not
 *   copied, the next line starting a new journal;
 * - an export: its parts appended, the file replaced when exported again,
 *   a card error said;
 * - the old place (\IC-705\LOGS) used where the journal already is.
 *
 * Calls made up (K1ABC, N0CALL). */
#include <stdio.h>
#include <stdlib.h>
#include "rtos.h"
#include "../fs/fat.c"
#include "../fs/sd_paths.c"
#include "../app/page_mem.c"
#include "../app/contest_card.c"

static uint8_t image[16 << 20];
static uint8_t zeros[64 * 512] __attribute__((aligned(4)));
static char got[CONTEST_FILE_MAX + 8192] __attribute__((aligned(4)));

/* the module's own state from zero (as at power on) */
static void reset_module(void)
{
    memset(&st, 0, sizeof st);
    memset(pend, 0, sizeof pend);
    pend_n = want_new = want_read = 0;
    x_n = x_first = 0;
    jdir = jdir_of = 0;
    need_nl = failed = 0;
    orphan = 0;
}

static void make_card(void)
{
    uint32_t cluster, size;
    FILE *fp;

    CHECK(book == 0);                   /* each test closes its page */
    reset_module();

    if (system("rm -f cc.img; mkfs.vfat -C -F 16 cc.img 16384 >/dev/null") || !(fp = fopen("cc.img", "rb"))) {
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
    CHECK_EQ(sdp_start(), 0);
}

/* a restart: the page closed, the module's own state from zero, the card
 * mounted afresh (what the card holds is all that is left) */
static void restart(void)
{
    uint32_t cluster, size;

    contest_card_close();
    contest_card_poll();
    CHECK_EQ(host_heap_blocks, 0);
    reset_module();
    cache_valid = 0;
    dirty = 0;
    CHECK_EQ(fat_mount(), 0);
    CHECK_EQ(fat_find_in(0, "IC-705", 1, &cluster, &size), 0);
    ic705_dir = cluster;
    CHECK_EQ(sdp_start(), 0);
}

/* the folder @kind's file @name is in: its text in got[], NUL-ended; its
 * size, -1 none */
static int file_in(int kind, const char *name)
{
    uint32_t dir, cl, size;

    if (sdp_find(kind, name, &dir, &cl, &size))
        return -1;
    if (size >= sizeof got)
        return -2;
    if (size)
        CHECK_EQ(fat_load(cl, size, (uint8_t *)got, sizeof got - 1), 0);
    got[size] = 0;
    return (int)size;
}

static int file(const char *name)
{
    return file_in(SDP_LOGS, name);
}

static const char *find(const char *s, const char *w)
{
    int n = (int)strlen(w);

    for (; *s; s++)
        if (!memcmp(s, w, n))
            return s;
    return 0;
}

static int count(const char *s)
{
    int k = 0;

    for (const char *p = got; (p = find(p, s)) != 0; p++)
        k++;
    return k;
}

static struct contest_qso qso(const char *call, uint32_t time)
{
    struct contest_qso q;

    memset(&q, 0, sizeof q);
    strcpy(q.call, call);
    strcpy(q.mode, "CW");
    strcpy(q.sent, "1B CT");
    strcpy(q.rcvd, "3A CT");
    q.date = 20260627;
    q.time = time;
    q.hz = 14025000;
    return q;
}

/* the page's way: the line, then into its book */
static int log_qso(const char *call, uint32_t time)
{
    struct contest_qso q = qso(call, time);
    char line[CONTEST_LINE_MAX];
    int n = contest_line_qso(line, sizeof line, &q);

    if (contest_card_line(line, n, q.date, q.time))
        return -1;
    return contest_book_add(contest_card_book(), &q);
}

static int status(void)
{
    struct contest_card_status s;

    contest_card_status(&s);
    return s.state;
}

/* open, read, ready */
static struct contest_book *open_page(void)
{
    CHECK_EQ(contest_card_open(), 0);
    CHECK_EQ(status(), CC_READING);
    CHECK(contest_card_book() == 0);    /* not the page's while being read */
    contest_card_poll();
    CHECK_EQ(status(), CC_READY);
    return contest_card_book();
}

static void test_journal(void)
{
    struct contest_card_status s;
    struct contest_setup set;
    struct contest_book *b;
    char line[CONTEST_LINE_MAX];
    int n, size;

    make_card();
    /* an empty card: an empty log; nothing written yet */
    b = open_page();
    CHECK(b != 0 && b->n == 0);
    CHECK_EQ(host_heap_blocks, 1);      /* the book only */
    contest_card_status(&s);
    CHECK(!s.no_card && !s.bad_read && s.load.lines == 0);
    CHECK_EQ(file(CONTEST_FILE), -1);
    /* the setup and three contacts, each line on its own poll */
    memset(&set, 0, sizeof set);
    set.preset = CONTEST_FD;
    strcpy(set.my_call, "N0CALL");
    strcpy(set.my_exch, "1B CT");
    n = contest_line_setup(line, sizeof line, &set);
    CHECK_EQ(contest_card_line(line, n, 0, 0), 0);
    b->set = set;
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    size = file(CONTEST_FILE);
    CHECK(size > 0 && count("\r\n") == 2);
    CHECK_EQ(log_qso("W2XYZ", 181500), 0);
    CHECK_EQ(log_qso("N3QQ", 182500), 0);
    contest_card_poll();
    CHECK(file(CONTEST_FILE) > size && count("\r\n") == 4);
    CHECK(find(got, "S|FD|N0CALL|1B CT|0*") == got);    /* appended: the first line still first */
    contest_card_status(&s);
    CHECK_EQ(s.written, 4);
    CHECK_EQ(s.pend, 0);
    CHECK_EQ(s.error, 0);
    /* in \SHACKBOX\LOGS; the old place not made */
    {
        uint32_t d, sz;
        char dir[32];

        CHECK_EQ(fat_find_in(ic705_dir, LOGS_DIR, 1, &d, &sz), E_NOFILE);
        contest_card_dir(dir, sizeof dir);
        CHECK_STR(dir, "\\SHACKBOX\\LOGS");
    }
    /* lines queue while the card is not polled: CONTEST_PEND, then not now */
    for (int i = 0; i < CONTEST_PEND; i++)
        CHECK_EQ(log_qso("K1ABC", 190000 + (uint32_t)i), 0);
    CHECK_EQ(log_qso("K1ABC", 191000), -1);
    contest_card_poll();
    file(CONTEST_FILE);
    CHECK_EQ(count("\r\n"), 4 + CONTEST_PEND);

    /* the page closed and the lines still waiting reach the card */
    CHECK_EQ(log_qso("N0CALL", 200000), 0);
    contest_card_close();
    CHECK_EQ(host_heap_blocks, 0);
    CHECK_EQ(contest_card_line("X", 1, 0, 0), -1);         /* closed: nothing more */
    contest_card_poll();
    file(CONTEST_FILE);
    CHECK_EQ(count("\r\n"), 5 + CONTEST_PEND);

    /* a restart: all read back */
    restart();
    b = open_page();
    CHECK_EQ(b->n, 4 + CONTEST_PEND);
    CHECK_STR(b->set.my_exch, "1B CT");
    CHECK_STR(b->q[0].call, "K1ABC");
    CHECK_STR(b->q[b->n - 1].call, "N0CALL");
    contest_card_status(&s);
    CHECK_EQ(s.load.lines, 5 + CONTEST_PEND);
    CHECK_EQ(s.load.bad, 0);
    CHECK_EQ(s.load.cut, 0);
    /* a removal (DEL) is a line too */
    n = contest_line_del(line, sizeof line, &b->q[b->n - 1]);
    CHECK_EQ(contest_card_line(line, n, 0, 0), 0);
    contest_book_remove(b, b->n - 1);
    restart();
    b = open_page();
    CHECK_EQ(b->n, 3 + CONTEST_PEND);
    contest_card_close();
}

/* a line cut by a power cut (part of it on the card), then a restart */
static void test_power_cut(void)
{
    struct contest_card_status s;
    struct contest_qso q = qso("W9CUT", 210000);
    struct contest_book *b;
    char line[CONTEST_LINE_MAX];
    uint32_t dir, cl, size;
    int n, before;

    make_card();
    b = open_page();
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    CHECK_EQ(log_qso("W2XYZ", 181500), 0);
    contest_card_poll();
    before = file(CONTEST_FILE);
    contest_card_close();
    /* every place the cut can fall inside a line */
    n = contest_line_qso(line, sizeof line, &q);
    for (int cut = 1; cut < n; cut++) {
        make_card();
        b = open_page();
        CHECK_EQ(log_qso("K1ABC", 180100), 0);
        CHECK_EQ(log_qso("W2XYZ", 181500), 0);
        contest_card_poll();
        CHECK_EQ(sdp_find(SDP_LOGS, CONTEST_FILE, &dir, &cl, &size), 0);
        CHECK_EQ(fat_append(dir, CONTEST_FILE, (const uint8_t *)line, (uint32_t)cut, 0x5D91, 0), 0);
        restart();
        b = open_page();
        contest_card_status(&s);
        CHECK_EQ(b->n, 2);              /* the cut line not taken */
        CHECK_EQ(s.load.cut, 1);           /* (no line end: cut, even if all but it is there) */
        CHECK_EQ(s.load.bad, 0);
        /* the next line on a line of its own: read back after a restart */
        CHECK_EQ(log_qso("N0CALL", 220000), 0);
        contest_card_poll();
        {
            struct contest_qso q2 = qso("N0CALL", 220000);
            char l2[CONTEST_LINE_MAX];

            CHECK_EQ(file(CONTEST_FILE), before + cut + 2 + contest_line_qso(l2, sizeof l2, &q2));
        }
        restart();
        b = open_page();
        contest_card_status(&s);
        CHECK_EQ(b->n, cut >= n - 2 ? 4 : 3);   /* cut in its CR LF: whole, the CR LF given again */
        CHECK_STR(b->q[b->n - 1].call, "N0CALL");
        CHECK_EQ(s.load.cut, 0);
        CHECK_EQ(s.load.bad, cut >= n - 2 ? 0 : 1);
        contest_card_close();
    }
    /* a card's zero-filled tail after a power cut (the size written, the
     * data not): those bytes skipped, the next line read */
    make_card();
    b = open_page();
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    CHECK_EQ(sdp_find(SDP_LOGS, CONTEST_FILE, &dir, &cl, &size), 0);
    CHECK_EQ(fat_append(dir, CONTEST_FILE, zeros, 300, 0x5D91, 0), 0);
    restart();
    b = open_page();
    CHECK_EQ(b->n, 1);
    CHECK_EQ(log_qso("N0CALL", 220000), 0);
    contest_card_poll();
    restart();
    b = open_page();
    CHECK_EQ(b->n, 2);
    contest_card_close();
}

/* card errors: a line not written is kept and written again; no card;
 * a journal that cannot be read is not appended to */
static void test_errors(void)
{
    struct contest_card_status s;
    struct contest_book *b;
    uint32_t dir, cl, size;
    int n;

    make_card();
    b = open_page();
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    CHECK_EQ(sdp_find(SDP_LOGS, CONTEST_FILE, &dir, &cl, &size), 0);
    /* the next write to the file's data fails, nothing written: the line
     * kept, the error said, not tried again until RETRY has passed */
    host_card_fail_write(v.data_lba + (cl - 2) * v.spc, 1);
    CHECK_EQ(log_qso("W2XYZ", 181500), 0);
    contest_card_poll();
    contest_card_status(&s);
    CHECK(host_card_failed());
    CHECK(s.error != 0);
    CHECK_EQ(s.pend, 1);
    CHECK_EQ(s.written, 1);
    host_rtos_ticks += 5000;
    contest_card_poll();                /* within the retry time: not tried */
    contest_card_status(&s);
    CHECK_EQ(s.pend, 1);
    host_rtos_ticks += 6000;
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.pend, 0);
    CHECK_EQ(s.error, 0);
    restart();
    b = open_page();
    CHECK_EQ(b->n, 2);                  /* the line given again read, any part of it skipped */
    CHECK_STR(b->q[1].call, "W2XYZ");
    contest_card_status(&s);
    CHECK_EQ(s.load.bad, 0);
    /* a card that says the write failed though it was done (the
     * folder's entry, the file's size in it, written last): fat.c reads
     * the entry back and finds it written, the line there once */
    CHECK_EQ(sdp_find(SDP_LOGS, CONTEST_FILE, &dir, &cl, &size), 0);
    host_card_fail_written(1);
    host_card_fail_write(v.data_lba + (dir - 2) * v.spc, 1);   /* its size, in the folder */
    CHECK_EQ(log_qso("N3QQ", 182500), 0);
    contest_card_poll();
    CHECK(host_card_failed());
    host_card_fail_written(0);
    contest_card_status(&s);
    CHECK_EQ(s.pend, 0);
    CHECK_EQ(s.error, 0);
    file(CONTEST_FILE);
    CHECK_EQ(count("N3QQ"), 1);
    restart();
    b = open_page();
    CHECK_EQ(b->n, 3);
    CHECK_STR(b->q[2].call, "N3QQ");
    contest_card_close();

    /* no card: an empty log, said; a line waits for a card */
    make_card();
    ic705_dir = 0;
    b = open_page();
    contest_card_status(&s);
    CHECK_EQ(s.no_card, 1);
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.error, E_NOCARD);
    CHECK_EQ(s.pend, 1);
    contest_card_close();

    /* too big to read: CC_TOOBIG, no book to log in, nothing appended */
    make_card();
    {
        uint32_t d;
        static uint8_t big[CONTEST_FILE_MAX + 512];

        memset(big, 'x', sizeof big);
        CHECK_EQ(sdp_write_dir(SDP_LOGS, 0x5D91, 0, &d), 0);
        CHECK_EQ(fat_write(d, CONTEST_FILE, big, sizeof big, 0x5D91, 0), 0);
    }
    CHECK_EQ(contest_card_open(), 0);
    contest_card_poll();
    CHECK_EQ(status(), CC_TOOBIG);
    CHECK(contest_card_book() == 0);
    CHECK_EQ(contest_card_line("Q", 1, 0, 0), -1);
    CHECK_EQ(host_heap_blocks, 1);      /* the read buffer not taken */
    /* NEW keeps it and starts an empty log */
    CHECK_EQ(contest_card_new(), 0);
    CHECK_EQ(contest_card_new(), -1);   /* already waiting */
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.new_state, 2);
    CHECK_EQ(s.new_k, 1);
    CHECK_EQ(status(), CC_READY);
    CHECK(contest_card_book() != 0 && contest_card_book()->n == 0);
    CHECK_EQ(file("CONT0001.TXT"), CONTEST_FILE_MAX + 512);
    CHECK_EQ(file(CONTEST_FILE), -1);
    contest_card_close();

    /* rubbish on the card: read without a crash, nothing taken from it */
    make_card();
    {
        uint32_t d;
        static uint8_t junk[20000];

        for (unsigned i = 0; i < sizeof junk; i++)
            junk[i] = (uint8_t)(i * 2654435761u >> 13);
        CHECK_EQ(sdp_write_dir(SDP_LOGS, 0x5D91, 0, &d), 0);
        CHECK_EQ(fat_write(d, CONTEST_FILE, junk, sizeof junk, 0x5D91, 0), 0);
    }
    b = open_page();
    CHECK_EQ(b->n, 0);
    contest_card_status(&s);
    CHECK(s.load.bad > 0);
    /* and the next line read back after it */
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    restart();
    b = open_page();
    CHECK_EQ(b->n, 1);
    contest_card_close();

    /* a card read error: not appended to (it could not be read) */
    make_card();
    b = open_page();
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    n = file(CONTEST_FILE);
    restart();
    CHECK_EQ(sdp_find(SDP_LOGS, CONTEST_FILE, &dir, &cl, &size), 0);
    host_card_fail_read(v.data_lba + (cl - 2) * v.spc, 1);
    CHECK_EQ(contest_card_open(), 0);
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.bad_read, 1);
    CHECK(contest_card_book() == 0);
    CHECK_EQ(contest_card_line("Q", 1, 0, 0), -1);
    CHECK_EQ(file(CONTEST_FILE), n);
    contest_card_close();
    CHECK_EQ(host_heap_blocks, 0);
}

/* the heap: the book only while the page is open; refused without the
 * room; the page closed while the journal is read */
static void test_heap(void)
{
    struct contest_card_status s;
    void *fill;

    make_card();
    CHECK_EQ(host_heap_blocks, 0);
    fill = pvPortMalloc(xPortGetFreeHeapSize() - 1000);
    CHECK_EQ(contest_card_open(), -1);
    CHECK_EQ(status(), CC_NOMEM);
    CHECK(contest_card_book() == 0);
    contest_card_close();
    vPortFree(fill);
    CHECK_EQ(host_heap_blocks, 0);
    /* room for the book, not for reading the journal */
    {
        struct contest_book *b = open_page();

        for (int i = 0; i < 40; i++) {
            CHECK_EQ(log_qso("K1ABC", 180000 + (uint32_t)i), 0);
            contest_card_poll();
        }
        CHECK_EQ(b->n, 40);
        contest_card_close();
    }
    fill = pvPortMalloc(xPortGetFreeHeapSize() - sizeof(struct contest_book) - HEAP_MARGIN - 600);
    CHECK_EQ(contest_card_open(), 0);
    contest_card_poll();
    CHECK_EQ(status(), CC_NOMEM);
    contest_card_close();
    vPortFree(fill);
    CHECK_EQ(host_heap_blocks, 0);
    /* closed while being read: given back by the card's side */
    CHECK_EQ(contest_card_open(), 0);
    want_read = 0;                      /* the remote task has started reading */
    orphan = 0;
    contest_card_close();
    CHECK_EQ(host_heap_blocks, 1);      /* not freed under the reader */
    CHECK(orphan != 0);
    book = orphan;                      /* (as read_journal held it) */
    want_read = 1;
    read_journal();
    book = 0;
    CHECK_EQ(host_heap_blocks, 0);
    CHECK(orphan == 0);
    contest_card_status(&s);
    CHECK_EQ(s.state, CC_CLOSED);
    /* many rounds: nothing kept */
    for (int i = 0; i < 50; i++) {
        open_page();
        contest_card_close();
    }
    CHECK_EQ(host_heap_blocks, 0);
}

static void test_new_export(void)
{
    struct contest_card_status s;
    struct contest_book *b;
    char *out;

    make_card();
    b = open_page();
    CHECK_EQ(log_qso("K1ABC", 180100), 0);
    contest_card_poll();
    /* NEW waits for the lines before it, then renames */
    CHECK_EQ(log_qso("W2XYZ", 181500), 0);
    CHECK_EQ(contest_card_new(), 0);
    CHECK_EQ(log_qso("N3QQ", 182500), -1);      /* not while NEW waits */
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.new_state, 2);
    CHECK_EQ(s.new_k, 1);
    file("CONT0001.TXT");
    CHECK(count("K1ABC") == 1 && count("W2XYZ") == 1);
    CHECK_EQ(file(CONTEST_FILE), -1);
    contest_book_clear(b);
    CHECK_EQ(log_qso("N3QQ", 182500), 0);
    contest_card_poll();
    file(CONTEST_FILE);
    CHECK(count("N3QQ") == 1 && count("K1ABC") == 0);
    CHECK_EQ(contest_card_new(), 0);
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.new_k, 2);
    CHECK(file("CONT0002.TXT") > 0 && count("N3QQ") == 1);
    CHECK(file("CONT0001.TXT") > 0 && count("K1ABC") == 1);
    /* NEW with nothing logged: nothing to keep */
    CHECK_EQ(contest_card_new(), 0);
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.new_state, 2);
    CHECK_EQ(s.new_k, 0);
    CHECK_EQ(file("CONT0003.TXT"), -1);

    /* an export in parts; exported again: replaced, not added to */
    for (int round = 0; round < 2; round++) {
        for (int part = 0; part < 3; part++) {
            CHECK((out = contest_card_export_space()) != 0);
            memset(out, 'a' + part, CONTEST_CHUNK);
            CHECK_EQ(contest_card_export_put("FD260627.LOG", CONTEST_CHUNK, part == 0), 0);
            CHECK(contest_card_export_space() == 0);    /* waiting */
            CHECK_EQ(contest_card_export_put("FD260627.LOG", 1, 0), -1);
            contest_card_poll();
        }
        CHECK_EQ(file("FD260627.LOG"), 3 * CONTEST_CHUNK);
        CHECK(got[0] == 'a' && got[CONTEST_CHUNK] == 'b' && got[2 * CONTEST_CHUNK] == 'c');
    }
    CHECK_EQ(contest_card_export_put("TOOLONGNAME.LOG", 10, 1), -1);
    CHECK_EQ(contest_card_export_put("FD.LOG", 0, 1), -1);
    CHECK_EQ(contest_card_export_put("FD.LOG", CONTEST_CHUNK + 1, 1), -1);
    /* a card error: said, the part let go */
    out = contest_card_export_space();
    memset(out, 'z', 100);
    ic705_dir = 0;
    jdir = 0;
    CHECK_EQ(contest_card_export_put("FD260627.ADI", 100, 1), 0);
    contest_card_poll();
    contest_card_status(&s);
    CHECK_EQ(s.export_error, E_NOCARD);
    CHECK(contest_card_export_space() != 0);
    contest_card_close();
    CHECK_EQ(host_heap_blocks, 0);
}

/* the journal already in \IC-705\LOGS: read and appended there */
static void test_old_place(void)
{
    struct contest_book *b;
    uint32_t d, cl, size;
    struct contest_qso q = qso("K1ABC", 180100);
    char line[CONTEST_LINE_MAX];
    int n = contest_line_qso(line, sizeof line, &q);

    make_card();
    CHECK_EQ(fat_mkdir(ic705_dir, LOGS_DIR, 0x5D91, 0, &d), 0);
    CHECK_EQ(fat_write(d, CONTEST_FILE, (const uint8_t *)line, (uint32_t)n, 0x5D91, 0), 0);
    b = open_page();
    CHECK_EQ(b->n, 1);
    CHECK_EQ(log_qso("N0CALL", 181000), 0);
    contest_card_poll();
    CHECK_EQ(fat_find_in(d, CONTEST_FILE, 0, &cl, &size), 0);
    CHECK_EQ(size, (uint32_t)(2 * n + 1));
    /* the card changed under the page (its folder found again): the
     * file's end not known, so the next line starts on a line of its own */
    jdir = jdir_of = 0;
    CHECK_EQ(log_qso("W2XYZ", 182000), 0);
    contest_card_poll();
    CHECK_EQ(fat_find_in(d, CONTEST_FILE, 0, &cl, &size), 0);
    CHECK_EQ(size, (uint32_t)(3 * n + 1 + 2));
    contest_card_close();
    restart();
    b = open_page();
    CHECK_EQ(b->n, 3);
    contest_card_close();
}

int main(void)
{
    test_journal();
    test_power_cut();
    test_errors();
    test_heap();
    test_new_export();
    test_old_place();
    return check_done("test_contest_card");
}
