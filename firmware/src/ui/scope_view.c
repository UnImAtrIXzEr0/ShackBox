/* The band scope's views: see scope_view.h */
#include "scope_view.h"

static const char *const names[SCOPE_VIEWS] = { "SP+WF", "SPEC", "WF", "3D" };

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
    return names[scope_view_valid(v)];
}
