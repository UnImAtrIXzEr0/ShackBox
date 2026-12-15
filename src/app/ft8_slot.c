/* FT8 slots: see ft8_slot.h */
#include "ft8_slot.h"

#define DAY_MS 86400000

int32_t ft8_utc_ms(int hh, int mm, int ss, uint32_t rmc_ms, uint32_t now_ms)
{
    uint32_t age = now_ms - rmc_ms;

    if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60 || age > 3000)
        return -1;
    return (int32_t)(((uint32_t)((hh * 60 + mm) * 60 + ss) * 1000u + age) % DAY_MS);
}

int ft8_slot_late(int32_t utc_ms)
{
    int into;

    if (utc_ms < 0)
        return -1;
    into = utc_ms % FT8_SLOT_MS;
    return into <= FT8_LATE_MS ? into : -1;
}

uint32_t ft8_slot_first(uint32_t w, int late_ms, uint32_t rate)
{
    return w - (uint32_t)late_ms * (rate / 1000u);
}

void ft8_lines_put(struct ft8_lines *l, const struct ft8_line *x)
{
    l->line[l->seq % FT8_LINES] = *x;
    l->seq++;
}

int ft8_lines_get(const struct ft8_lines *l, uint32_t i, struct ft8_line *out)
{
    if (i >= l->seq || l->seq - i > FT8_LINES)
        return -1;
    *out = l->line[i % FT8_LINES];
    return 0;
}
