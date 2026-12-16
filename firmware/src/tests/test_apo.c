/* apo.c: Auto Power OFF's values and when it is due */
#include "host.h"
#include "../app/apo.c"

static void values(void)
{
    CHECK_EQ(apo_next(0), 30);
    CHECK_EQ(apo_next(30), 60);
    CHECK_EQ(apo_next(60), 90);
    CHECK_EQ(apo_next(90), 120);
    CHECK_EQ(apo_next(120), 0);
    CHECK_EQ(apo_next(45), 0);          /* not valid: OFF */
    CHECK_EQ(apo_next(-1), 0);
    CHECK(apo_ok(0) && apo_ok(120) && !apo_ok(15) && !apo_ok(150));
    apo_load(60);
    CHECK_EQ(apo_min, 60);
    apo_load(255);                      /* a blank or later value: OFF */
    CHECK_EQ(apo_min, 0);
    apo_load(31);
    CHECK_EQ(apo_min, 0);
}

static void due(void)
{
    CHECK(!apo_due(0, 0, 0xFFFFFFF0u));             /* OFF: never */
    CHECK(!apo_due(30, 1000, 1000 + 30 * 60000u - 1));
    CHECK(apo_due(30, 1000, 1000 + 30 * 60000u));
    CHECK(!apo_due(120, 5, 5 + 119 * 60000u));
    CHECK(apo_due(120, 5, 5 + 120 * 60000u));
    /* the ms counter wrapping */
    CHECK(!apo_due(30, 0xFFFFFF00u, 0x100u));
    CHECK(apo_due(30, 0xFFFFFF00u, 0xFFFFFF00u + 30 * 60000u));
    CHECK(!apo_due(45, 0, 0xFFFFFFF0u));            /* not a value: never */
}

int main(void)
{
    values();
    due();
    return check_done("test_apo");
}
