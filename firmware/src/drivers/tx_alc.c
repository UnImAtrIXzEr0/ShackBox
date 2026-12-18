/* A software ALC for SSB, OFF in this build: see tx_alc.h */
#include "tx_alc.h"

int tx_alc_step(int q, int alc_pct)
{
    if (q > TX_ALC_ONE || q < TX_ALC_FLOOR)
        q = TX_ALC_ONE;                 /* not a trim: as if fresh */
    if (alc_pct > TX_ALC_HIGH)
        q = (int)((long long)q * TX_ALC_DOWN >> 15);
    else if (alc_pct >= 0 && alc_pct < TX_ALC_LOW)
        q = (int)((long long)q * TX_ALC_UP >> 15);
    return q < TX_ALC_FLOOR ? TX_ALC_FLOOR : q > TX_ALC_ONE ? TX_ALC_ONE : q;
}
