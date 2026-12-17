/* The band scope's views: see scope_view.h */
#include "scope_view.h"
#include "lang.h"

static const uint16_t names[SCOPE_VIEWS] = { STR_SVIEW_SP_WF, STR_SVIEW_SPEC, STR_SVIEW_WF, STR_SVIEW_3D };

int scope_view_valid(int v)
{
    return v >= 0 && v < SCOPE_VIEWS ? v : 0;
}

int scope_view_next(int v)
{
    return (scope_view_valid(v) + 1) % SCOPE_VIEWS;
}

const char *scope_view_name(int v)
{
    return tr_id(names[scope_view_valid(v)]);
}
