/* home_seq.c: *PIN CODE # entries, the digit timeout, wrong PINs and the
 * lockout */
#include "host.h"
#include "../app/home_seq.c"

static struct home_seq s;
static uint32_t now = 1000;
static char code[HOME_CODE_MAX + 1];

#define LOCK_MS (15 * 60000u)

/* @keys, 300 ms apart: the last result that was not HS_NONE (or HS_NONE) */
static enum home_seq_result keys(const char *k)
{
    enum home_seq_result last = HS_NONE, r;

    for (; *k; k++) {
        now += 300;
        r = home_seq_digit(&s, *k, now, "4711", 3, LOCK_MS, code);
        if (r != HS_NONE)
            last = r;
    }
    return last;
}

static void test_codes(void)
{
    home_seq_init(&s);
    CHECK_EQ(keys("*471112#"), HS_CODE);
    CHECK_STR(code, "12");
    CHECK_EQ(keys("*4711A#"), HS_CODE);
    CHECK_STR(code, "A");
    CHECK_EQ(keys("*4711#"), HS_CODE);  /* the PIN alone: an empty code */
    CHECK_STR(code, "");
    CHECK_EQ(keys("123#"), HS_NONE);    /* no '*': nothing */
    CHECK_EQ(keys("12*471131#"), HS_CODE);      /* digits before '*' ignored */
    CHECK_STR(code, "31");
    CHECK_EQ(keys("*99*471131#"), HS_CODE);     /* a second '*' starts again */
    CHECK_STR(code, "31");
    CHECK_EQ(keys("*4711"), HS_NONE);   /* left: dropped after 5 s */
    now += HOME_SEQ_DIGIT_MS + 1;
    CHECK_EQ(keys("12#"), HS_NONE);
    CHECK_EQ(keys("*47111234567#"), HS_CODE);   /* 7 digits */
    CHECK_STR(code, "1234567");
    CHECK_EQ(keys("*471112345678#"), HS_CODE);  /* HOME_CODE_MAX */
    CHECK_STR(code, "12345678");
}

static void test_lockout(void)
{
    home_seq_init(&s);
    CHECK_EQ(keys("*123412#"), HS_BAD_PIN);
    CHECK_EQ(keys("*471#"), HS_BAD_PIN);        /* short */
    CHECK_EQ(keys("*471112#"), HS_CODE);        /* right: the count cleared */
    CHECK_EQ(keys("*000012#"), HS_BAD_PIN);
    CHECK_EQ(keys("*47110000000000000#"), HS_BAD_PIN);   /* too long */
    CHECK_EQ(keys("*999912#"), HS_LOCKED_NOW);
    CHECK(home_seq_locked(&s, now) > LOCK_MS - 1000);
    CHECK_EQ(keys("*471112#"), HS_LOCKED);      /* even the right PIN */
    now += LOCK_MS;
    CHECK_EQ(home_seq_locked(&s, now), 0);
    CHECK_EQ(keys("*471112#"), HS_CODE);
    CHECK_STR(code, "12");
    CHECK_EQ(keys("*1#"), HS_BAD_PIN);          /* counted from 0 again */
    CHECK_EQ(keys("*1#"), HS_BAD_PIN);
    CHECK_EQ(keys("*1#"), HS_LOCKED_NOW);
    /* no PIN: refused, not counted */
    home_seq_init(&s);
    for (int i = 0; i < 5; i++)
        CHECK_EQ(home_seq_digit(&s, "*12#"[i % 4], now += 300, "", 3, LOCK_MS, code), i % 4 == 3 ? HS_NO_PIN : HS_NONE);
    CHECK_EQ(home_seq_locked(&s, now), 0);
    CHECK_STR(home_seq_name(HS_LOCKED), "refused: locked");
}

static void test_clock_wraps(void)
{
    home_seq_init(&s);
    now = 0xFFFFF000u;                  /* the ms count wrapping mid-entry and mid-lock */
    CHECK_EQ(keys("*1#*1#*1#"), HS_LOCKED_NOW);
    CHECK(home_seq_locked(&s, now + 60000) > 0);
    CHECK_EQ(home_seq_locked(&s, now + LOCK_MS), 0);
    now += LOCK_MS;
    CHECK_EQ(keys("*471112#"), HS_CODE);
}

int main(void)
{
    test_codes();
    test_lockout();
    test_clock_wraps();
    return check_done("test_home_seq");
}
