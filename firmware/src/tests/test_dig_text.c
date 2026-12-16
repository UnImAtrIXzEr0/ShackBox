/* dig_text.c: decoded text tidied and kept to its size */
#include "host.h"
#include "../app/dig_text.c"

static struct dig_text t;

static void puts_(const char *s)
{
    while (*s)
        dig_text_put(&t, (unsigned char)*s++);
}

int main(void)
{
    uint32_t seq;

    dig_text_clear(&t);
    CHECK_STR(t.buf, "");
    puts_("  CQ CQ  DE\tW1AW\r\r\nK\x07 \x80~");
    CHECK_STR(t.buf, "CQ CQ DE W1AW\nK ~");
    CHECK_EQ(t.len, 17);

    /* a space before a line break: the break alone */
    dig_text_clear(&t);
    puts_("RYRY \r\n\n TEST");
    CHECK_STR(t.buf, "RYRY\nTEST");

    /* every change counts; nothing kept, no count */
    seq = t.seq;
    dig_text_put(&t, 1);
    dig_text_put(&t, '\n');
    puts_("\n ");
    CHECK_EQ(t.seq, seq + 1);           /* the one break */
    dig_text_put(&t, 'E');
    CHECK_EQ(t.seq, seq + 2);
    dig_text_clear(&t);
    CHECK_EQ(t.seq, seq + 3);
    CHECK_EQ(t.len, 0);

    /* full: the oldest quarter goes, up to a word's end; the newest stays */
    for (int i = 0; i < DIG_TEXT_N; i++)
        dig_text_put(&t, i % 10 == 9 ? ' ' : 'A' + i % 10);
    CHECK_EQ(t.len, DIG_TEXT_N);
    CHECK_EQ(t.buf[DIG_TEXT_N], 0);
    dig_text_put(&t, 'Z');
    CHECK_EQ(t.len, DIG_TEXT_N - (DIG_TEXT_N / 4 + 10) + 1);
    CHECK_EQ(t.buf[0], 'A');            /* at a word's start */
    CHECK_EQ(t.buf[t.len - 1], 'Z');
    CHECK_EQ(t.buf[t.len], 0);

    /* no break to cut at: exactly a quarter */
    dig_text_clear(&t);
    for (int i = 0; i < DIG_TEXT_N; i++)
        dig_text_put(&t, 'X');
    dig_text_put(&t, 'Y');
    CHECK_EQ(t.len, DIG_TEXT_N - DIG_TEXT_N / 4 + 1);
    CHECK_EQ(t.buf[t.len - 1], 'Y');
    for (int i = 0; i < 5000; i++)      /* and it stays in bounds */
        dig_text_put(&t, i % 7 ? 'Q' : '\n');
    CHECK(t.len <= DIG_TEXT_N);
    CHECK_EQ(t.buf[t.len], 0);
    return check_done("test_dig_text");
}
