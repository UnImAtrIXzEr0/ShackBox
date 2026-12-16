/* The transmit audio's source 4: the ARM's sound (txsrc.h).

   The ARM's sound reaches us on DCR_PLAY, a 16-bit sample a frame
   tagged 1 (main.c play_take()); until now only played, in the digital
   voice modes. With the word 7B 00 00 04 it is also the transmit audio,
   at a fixed level: full scale (Q15 1.0) a full-scale tone, |z| = PEAK
   in SSB (tx.c, DATA_GAIN), no MIC GAIN.

   The ARM's stream can start, stop or break off (its ring ran dry, a
   task stalled, the feature turned off). Sound that stops dead is a
   step, and a step's spectrum is wide. So the stream goes through a
   delay of TXSRC_DELAY samples, and its start and end are faded with a
   raised cosine TXSRC_FADE_N long:
     - a sample after silence (at the start, or after a stop): the
       stream's first TXSRC_FADE_N samples are faded in as they come;
     - TXSRC_STALE_N frames in a row without a sample: stopped. The
       delay is TXSRC_FADE_N + TXSRC_STALE_N, so the TXSRC_FADE_N samples
       up to the last one are all still in the delay: they are faded out
       there, to 0 on the last. A shorter gap passes as it is (its
       frames are 0: the ARM had nothing).
   Another source selected: silence, the delay cleared; selected again,
   it starts from silence.

       OFF --selected--> IDLE --a sample--> FADE_IN --FADE_N samples--> LIVE
                          ^                    |                          |
                          +-- FADE_OUT <-------+------ STALE_N gap -------+
   (FADE_OUT: until the faded end has left the delay.)

   Cost: a few operations a frame; at a stop, TXSRC_FADE_N multiplies
   once; the fade's table (TXSRC_FADE_N words) made at the first frame
   selected, by rotation. */

#include "txsrc.h"
#include "filt.h"

static float ts_ring[TXSRC_DELAY];      /* the delay: samples, faded */
static float ts_fade[TXSRC_FADE_N];     /* 0.5 - 0.5 cos(pi k / FADE_N), k = 0.. */
static int ts_made;                     /* ts_fade made */
static int ts_at;                       /* the oldest sample's index, where the new one goes */
static int ts_on;                       /* selected */
static int ts_in;                       /* the fade-in's step: samples taken since silence */
static int ts_miss = TXSRC_STALE_N;     /* frames in a row without a sample */
static int ts_tail;                     /* frames until the faded end has gone out */

static void fade_make(void)
{
  struct nco o;
  int k;

  nco_set(&o, 0.5f * FS / (float)TXSRC_FADE_N);   /* half a turn in FADE_N */
  for (k = 0; k < TXSRC_FADE_N; k++) {
    ts_fade[k] = 0.5f - 0.5f * o.c;
    nco_step(&o);
  }
  ts_made = 1;
}

int txsrc_state(void)
{
  if (!ts_on)
    return TXSRC_OFF;
  if (ts_tail)
    return TXSRC_FADE_OUT;
  if (ts_miss >= TXSRC_STALE_N)
    return TXSRC_IDLE;
  return ts_in < TXSRC_FADE_N ? TXSRC_FADE_IN : TXSRC_LIVE;
}

float txsrc_frame(int selected, int present, int sample)
{
  float out, x = 0.0f;
  int k, j;

  if (!selected) {
    if (ts_on) {
      for (k = 0; k < TXSRC_DELAY; k++)
        ts_ring[k] = 0.0f;
      ts_on = ts_in = ts_tail = 0;
      ts_miss = TXSRC_STALE_N;
    }
    return 0.0f;
  }
  if (!ts_made)
    fade_make();
  ts_on = 1;

  if (present) {
    x = (float)sample * (1.0f / 32768.0f);
    if (ts_in < TXSRC_FADE_N)
      x *= ts_fade[ts_in++];    /* fading in */
    ts_miss = 0;
  } else if (ts_miss < TXSRC_STALE_N && ++ts_miss == TXSRC_STALE_N) {
    /* stopped: the last sample, TXSRC_STALE_N - 1 before this one, and
       the TXSRC_FADE_N - 1 before it, faded out where they wait */
    j = ts_at - TXSRC_STALE_N;
    for (k = 0; k < TXSRC_FADE_N; k++, j--) {
      if (j < 0)
        j += TXSRC_DELAY;
      ts_ring[j] *= ts_fade[k];
    }
    ts_in = 0;                  /* the next sample fades in */
    ts_tail = TXSRC_FADE_N + 1; /* the last goes out TXSRC_FADE_N frames on */
  }
  if (ts_tail)
    ts_tail--;

  out = ts_ring[ts_at];         /* TXSRC_DELAY frames old */
  ts_ring[ts_at] = x;
  if (++ts_at == TXSRC_DELAY)
    ts_at = 0;
  return out;
}
