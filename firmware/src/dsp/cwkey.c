/* CW keying from the ARM: see cwkey.h */

#include "cwkey.h"

static int ck_gate;             /* the 71 C0 word: keyed CW */
static int ck_runs[CWKEY_N];    /* bit 16 the key, bits 15..0 ms */
static int ck_rd, ck_wr;        /* counts: equal, empty */
static int ck_left;             /* samples left of the run playing */
static int ck_down;             /* the key now */
static int ck_held;             /* samples the key has been down without a break */
static int ck_stuck;            /* cut for a too long key-down: up until a gate word */
static int ck_n_under, ck_n_over, ck_n_stuck;

static void ck_empty(void)
{
  ck_rd = ck_wr = 0;
  ck_left = 0;
  ck_down = 0;
  ck_held = 0;
}

static int ck_count(int n)
{
  return n < 255 ? n + 1 : 255;
}

void cwkey_word(int w)
{
  if (w & 0x800000) {           /* a gate word */
    ck_gate = (w >> 22) & 1;
    ck_stuck = 0;
    ck_empty();
    return;
  }
  if (!(w & 0xFFFF) || ck_stuck)
    return;
  if (ck_wr - ck_rd >= CWKEY_N) {       /* the ARM too far ahead: never meant */
    ck_n_over = ck_count(ck_n_over);
    ck_empty();
    return;
  }
  ck_runs[ck_wr & (CWKEY_N - 1)] = w & 0x1FFFF;
  ck_wr++;
}

int cwkey_gate(void)
{
  return ck_gate;
}

int cwkey_step(void)
{
  int w;

  if (ck_left == 0) {
    if (ck_rd == ck_wr) {       /* nothing queued: key up */
      if (ck_down)
        ck_n_under = ck_count(ck_n_under);
      ck_down = 0;
      ck_held = 0;
      return 0;
    }
    w = ck_runs[ck_rd & (CWKEY_N - 1)];
    ck_rd++;
    ck_down = (w >> 16) & 1;
    ck_left = (w & 0xFFFF) * CWKEY_SPMS;
  }
  ck_left--;
  if (!ck_down) {
    ck_held = 0;
    return 0;
  }
  if (++ck_held > CWKEY_MAX_DOWN_MS * CWKEY_SPMS) {
    ck_n_stuck = ck_count(ck_n_stuck);
    ck_empty();
    ck_stuck = 1;
    return 0;
  }
  return 1;
}

int cwkey_counts(void)
{
  int c = ck_n_under | ck_n_over << 8 | ck_n_stuck << 16;

  ck_n_under = ck_n_over = ck_n_stuck = 0;
  return c;
}
