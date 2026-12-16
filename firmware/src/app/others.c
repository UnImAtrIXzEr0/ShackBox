/* SET > Others' Information lines: see others.h */
#include "lib.h"
#include "others.h"

/* one reply's four characters; 0 if it is not one */
static int tag_half(uint32_t v, char *out)
{
    out[0] = (char)(v >> 16);
    out[1] = (char)(v >> 8);
    out[2] = (char)v;
    out[3] = (char)('0' + (v >> 24 & 0xF));
    if (v >> 28 != 0xF || (v >> 24 & 0xF) > 9)
        return 0;
    for (int i = 0; i < 3; i++)
        if (out[i] < ' ' || out[i] > '~')
            return 0;
    return 1;
}

void others_tag(uint32_t first, uint32_t second, char *out)
{
    if (!tag_half(first, out) || !tag_half(second, out + 4)) {
        out[0] = '-';
        out[1] = 0;
        return;
    }
    out[8] = 0;
}

void others_uptime(char *out, int size, uint32_t secs)
{
    uint32_t d = secs / 86400, h = secs / 3600 % 24, m = secs / 60 % 60, s = secs % 60;

    if (d)
        format(out, size, "%lu d %02lu:%02lu:%02lu", (unsigned long)d, (unsigned long)h,
               (unsigned long)m, (unsigned long)s);
    else
        format(out, size, "%lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
}

void others_gps(char *out, int size, const struct gps_state *g)
{
    int view = 0;

    for (int i = 0; i < 5; i++)
        view += g->in_view[i];
    if (!g->on)
        format(out, size, "off");
    else if (!g->answering)
        format(out, size, "on, not answering yet");
    else if (!g->fix)
        format(out, size, "on, no fix yet, %d satellites in view", view);
    else
        format(out, size, "%s fix, %d satellites used", g->fix_type == 2 ? "2D" : "3D", g->sats);
}
