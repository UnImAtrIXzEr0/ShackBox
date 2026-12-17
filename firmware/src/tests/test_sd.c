/* sd.c's wait limit (expired): a time, and a count of polls in case the
 * clock stood still. The count belongs to one wait: after hours of card
 * use the polls of all the waits before must not end a new one at once. */
#include "host.h"
#include "../drivers/sd.c"

int main(void)
{
    uint32_t t0;
    int first;

    /* a new wait after many polls (100 million is a few hours of card
     * writes waiting for the card): not over at its first poll */
    polls = POLL_LIMIT;
    t0 = ticks();
    first = expired(t0, 1000);
    CHECK_EQ(first, 0);

    /* the time still ends it */
    host_ticks += 1001 * TICKS_PER_MS;
    CHECK(expired(t0, 1000));

    /* within one wait (the same start) the polls still count: past the
     * limit it ends, whatever the clock says */
    t0 = ticks();
    CHECK_EQ(expired(t0, 1000), 0);
    polls = POLL_LIMIT;
    CHECK(expired(t0, 1000));
    return check_done("test_sd");
}
