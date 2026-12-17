/* A touch on a spot: the receiver tuned to it (pota_spot.h). Only
 * radio_request(), the same call a band key makes: a frequency and a
 * mode for the receiver. Nothing here keys the transmitter, and
 * tests/test_pota_spot.c and tools/test_tx_paths.py check that it never
 * does. */
#include "pota_spot.h"
#include "radio.h"

int pota_tune_to(const struct pota_spot *s)
{
    uint32_t hz;
    int mode;

    if (!s || pota_spot_tune(s, &hz, &mode))
        return -1;
    radio_request(hz, mode);
    return 0;
}
