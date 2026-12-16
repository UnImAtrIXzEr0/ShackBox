/* Auto Power OFF: see apo.h */
#include "apo.h"

volatile int apo_min;

int apo_ok(int min)
{
    return min == 0 || min == 30 || min == 60 || min == 90 || min == 120;
}

int apo_next(int min)
{
    return !apo_ok(min) || min >= 120 ? 0 : min + 30;
}

void apo_load(uint8_t code)
{
    apo_min = apo_ok(code) ? code : 0;
}

int apo_due(int min, uint32_t last, uint32_t now)
{
    return min > 0 && apo_ok(min) && now - last >= (uint32_t)min * 60000u;
}
