/* The band scope's scale (ui/scope_scale.h): REF and the grid's dB a row */
#include "host.h"
#include "../ui/scope_scale.h"

int main(void)
{
    int same = 1, in = 1;

    /* REF 0, 10 dB a row: the DSP's levels unchanged; db_row 0 as 10 */
    for (int l = 0; l < 256; l++)
        same &= scope_scale(l, 0, 10) == l && scope_scale(l, 0, 0) == l;
    CHECK(same);

    /* a 5 dB bump (21 levels) over a noise floor 6 dB up (25 levels):
     * at 2 dB a row five times as tall as at 10 */
    {
        int floor = 25, bump = 25 + 21;
        int d10 = scope_scale(bump, 0, 10) - scope_scale(floor, 0, 10);
        int d2 = scope_scale(bump, 0, 2) - scope_scale(floor, 0, 2);

        CHECK_EQ(d10, 21);
        CHECK(d2 >= 5 * d10 - 5 && d2 <= 5 * d10 + 5);
    }
    /* the bottom stays: 0 is 0 at every zoom */
    for (int k = 0; k < SCOPE_DB_ROWS_N; k++)
        CHECK_EQ(scope_scale(0, 0, SCOPE_DB_ROWS[k]), 0);
    /* REF moves the levels by its dB: +10 dB, 42 or 43 levels at 10 dB a
     * row; -20 takes a weak noise floor under the bottom */
    {
        int up = scope_scale(100, 10, 10) - scope_scale(100, 0, 10);

        CHECK(up >= 42 && up <= 43);
        CHECK_EQ(scope_scale(30, -20, 10), 0);
        CHECK_EQ(scope_scale(250, 20, 2), 255);
        CHECK_EQ(scope_scale(255, 20, 10), 255);
    }
    /* never out of 0..255, any setting (the result is a uint8_t: this
     * checks the clamp, not wrap-round, by monotony) */
    for (int r = -SCOPE_REF_MAX; r <= SCOPE_REF_MAX; r++)
        for (int k = 0; k < SCOPE_DB_ROWS_N; k++)
            for (int l = 1; l < 256; l++)
                in &= scope_scale(l, r, SCOPE_DB_ROWS[k]) >= scope_scale(l - 1, r, SCOPE_DB_ROWS[k]);
    CHECK(in);

    /* the knob's steps along the list, held at its ends */
    CHECK_EQ(scope_db_row_step(10, 1), 8);
    CHECK_EQ(scope_db_row_step(10, -1), 10);
    CHECK_EQ(scope_db_row_step(2, 1), 2);
    CHECK_EQ(scope_db_row_step(5, -2), 8);
    CHECK_EQ(scope_db_row_step(10, 9), 2);
    CHECK_EQ(scope_db_row_step(7, 0), 6);       /* not a step: the next narrower */
    CHECK_EQ(scope_db_row_step(0, 0), 10);      /* 0 (unset): the default */
    CHECK_EQ(scope_db_row_step(0, 1), 8);

    return check_done("test_scope_scale");
}
