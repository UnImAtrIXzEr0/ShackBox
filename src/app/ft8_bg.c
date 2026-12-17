/* FT8 in background: see ft8_bg.h */
#include "ft8_bg.h"
#include "ft8_view.h"
#include "shackbox_rxmode.h"

int ft8_bg_mode(const struct ft8_bg_in *in)
{
    if (!in->setting || in->page || !in->usb || in->sql_shut)
        return FT8_BG_OFF;
    /* the work area: another user asking for it, or holding it, first;
     * not the mode detector, which gives way (autoid_rx.h) */
    if (in->other_on || (in->owner != SBX_RXMODE_NONE && in->owner != SBX_RXMODE_FT8 &&
                         in->owner != SBX_RXMODE_FT4 && in->owner != SBX_RXMODE_DETECT))
        return FT8_BG_OFF;
    if (ft8_is_dial(in->dial_hz, 0))
        return FT8_BG_FT8;
    if (ft8_is_dial(in->dial_hz, 1))
        return FT8_BG_FT4;
    return FT8_BG_OFF;
}

int ft8_bg_want(int page, int page_ft4, int bg, int *ft4)
{
    if (page) {
        *ft4 = !!page_ft4;
        return 1;
    }
    *ft4 = bg == FT8_BG_FT4 ? 1 : bg == FT8_BG_FT8 ? 0 : !!page_ft4;
    return bg != FT8_BG_OFF;
}

int ft8_bg_want_scout(int page, int page_ft4, int scout, int bg, int *ft4)
{
    if (!page && scout) {
        *ft4 = 0;
        return 1;
    }
    return ft8_bg_want(page, page_ft4, bg, ft4);
}

int ft8_bg_sql(struct ft8_bg_sql *s, int open, uint32_t now_ms)
{
    if (open) {
        s->closed = 0;
        return 0;
    }
    if (!s->closed) {
        s->closed = 1;
        s->since_ms = now_ms;
    }
    return now_ms - s->since_ms >= FT8_BG_SQL_MS;
}
