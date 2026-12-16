/* SET > Time Set's lines: see timeset.h */
#include "lib.h"
#include "timeset.h"

int timeset_ok(const struct gps_state *g, uint32_t now)
{
    return g->on && g->time_ok && now - g->rmc_ms <= TIMESET_STALE_MS;
}

void timeset_date(char *out, int size, const struct gps_state *g, uint32_t now)
{
    if (timeset_ok(g, now))
        format(out, size, "%04d-%02d-%02d", g->year, g->month, g->day);
    else
        format(out, size, "--");
}

void timeset_utc(char *out, int size, const struct gps_state *g, uint32_t now)
{
    if (timeset_ok(g, now))
        format(out, size, "%02d:%02d:%02d", g->hh, g->mm, g->ss);
    else
        format(out, size, "--");
}

void timeset_local(char *out, int size, const struct gps_state *g, uint32_t now, int offset_q)
{
    int m;

    if (!timeset_ok(g, now)) {
        format(out, size, "--");
        return;
    }
    m = g->hh * 60 + g->mm + offset_q * 15;
    format(out, size, "%02d:%02d:%02d%s", (m + 1440) % 1440 / 60, (m + 1440) % 60, g->ss,
           m < 0 ? " -1d" : m >= 1440 ? " +1d" : "");
}

void timeset_sync(char *out, int size, const struct gps_state *g, uint32_t now)
{
    if (!g->on)
        format(out, size, "GPS off");
    else if (!g->time_ok)
        format(out, size, "waiting for the GPS");
    else if (!timeset_ok(g, now))
        format(out, size, "lost %u s ago", (unsigned)((now - g->rmc_ms) / 1000));
    else
        format(out, size, "from the GPS");
}
