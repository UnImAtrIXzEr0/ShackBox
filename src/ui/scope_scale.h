/* The band scope's scale: the DSP's levels (0..255 over 60 dB, 6 rows of
 * 10 dB) as the screen shows them, with stock's REF and a zoom.
 *
 *   ref_db   -20..+20: every level up (or down) that many dB, as stock's
 *            REF: up, weaker signals clear the bottom
 *   db_row   the grid's dB a row, SCOPE_DB_ROWS[]: 10 is the DSP's own
 *            60 dB top to bottom; 2, 12 dB: a 5 dB bump five times taller
 *
 * The bottom stays where it is (REF 0): 0 dB on the old scale is 0 on
 * the new one, and the scale grows upwards from there. */
#ifndef SCOPE_SCALE_H
#define SCOPE_SCALE_H

#include <stdint.h>

#define SCOPE_REF_MAX 20
#define SCOPE_DB_ROW_DEFAULT 10
#define SCOPE_DB_ROWS_N 7
/* the steps of db_row, widest first: the MULTI knob goes along them */
static const uint8_t SCOPE_DB_ROWS[SCOPE_DB_ROWS_N] = { 10, 8, 6, 5, 4, 3, 2 };

/* @level (0..255 over 60 dB) on the scale; 0..255 */
static inline uint8_t scope_scale(int level, int ref_db, int db_row)
{
    int v;

    if (db_row <= 0)
        db_row = SCOPE_DB_ROW_DEFAULT;
    /* level is level * 60 / 255 dB; + ref_db; over 6 * db_row dB */
    v = (level * 60 + ref_db * 255) / (6 * db_row);
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* @db_row (0: the default) moved @steps along SCOPE_DB_ROWS (positive:
 * narrower, zoomed in); stays within the list */
static inline int scope_db_row_step(int db_row, int steps)
{
    int i = 0;

    if (db_row <= 0)
        db_row = SCOPE_DB_ROW_DEFAULT;
    while (i < SCOPE_DB_ROWS_N - 1 && SCOPE_DB_ROWS[i] > db_row)
        i++;
    i += steps;
    if (i < 0)
        i = 0;
    if (i > SCOPE_DB_ROWS_N - 1)
        i = SCOPE_DB_ROWS_N - 1;
    return SCOPE_DB_ROWS[i];
}

#endif
