/* ui/scope_view.c: the band scope's views, picked or stepped through */
#include "host.h"
#include "../ui/scope_view.c"

int main(void)
{
    /* picked from the popup: the tile touched; anything else both pictures */
    for (int v = 0; v < SCOPE_VIEWS; v++)
        CHECK_EQ(scope_view_valid(v), v);
    CHECK_EQ(scope_view_valid(SCOPE_VIEWS), 0);
    CHECK_EQ(scope_view_valid(-1), 0);
    CHECK_EQ(scope_view_valid(255), 0);         /* a setting saved by another program */

    /* held: SP+WF -> SPEC -> WF -> 3D -> SP+WF */
    CHECK_EQ(scope_view_next(0), 1);
    CHECK_EQ(scope_view_next(1), 2);
    CHECK_EQ(scope_view_next(2), 3);
    CHECK_EQ(scope_view_next(3), 0);
    CHECK_EQ(scope_view_next(200), 1);          /* from none: as from both */

    /* the names */
    CHECK(host_same(scope_view_name(0), "SP+WF"));
    CHECK(host_same(scope_view_name(1), "SPEC"));
    CHECK(host_same(scope_view_name(2), "WF"));
    CHECK(host_same(scope_view_name(3), "3D"));
    CHECK(host_same(scope_view_name(9), "SP+WF"));
    return check_done("test_scope_view");
}
