/* Instant replay on the SHARC: see replay.h */
#include "replay.h"

int replay_on;

void replay_word(int w)
{
  replay_on = w & 1;
}

float replay_out(float live, int transmitting, int sound)
{
  if (replay_on && !transmitting)
    return (float)sound * (1.0f / 32768.0f);
  return live;
}
