/* Host test of the FT8 caller selection C interface. */
#include "shackbox_ft8pick.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int calls;
static int worked(void *ctx, const char *call, const char *grid) {
    (void)ctx;
    calls++;
    if (!strcmp(call, "K1ABC")) return 1;        /* dupe */
    if (!strcmp(grid, "FN42")) return 4;         /* grid already worked */
    return 0;
}

int main(void) {
    struct sbx_ft8pick_choice c;
    sbx_ft8pick_clear();
    CHECK(sbx_ft8pick_add("CQ K1ABC FN31", 10, 1000, 0) == 0);
    CHECK(sbx_ft8pick_add("CQ K2DEF FN42", 3, 1200, 0) == 0);
    CHECK(sbx_ft8pick_add("CQ K3GHI EM73", -12, 1400, 1) == 0);
    CHECK(sbx_ft8pick_choose("W9XYZ", -20, SBX_FT8PICK_CQ, worked, NULL, &c) == 1);
    /* K1ABC dupe; K2DEF 3+10 = 13; K3GHI -12+10+20 = 18. */
    CHECK(c.index == 2 && c.kind == SBX_FT8PICK_KIND_CQ && !strcmp(c.call, "K3GHI") && !strcmp(c.grid, "EM73"));
    CHECK(c.tx_odd == 0 && c.score == 18 && calls == 3);
    /* Someone calling us wins. */
    CHECK(sbx_ft8pick_add("W9XYZ K4JKL -15", -15, 1600, 1) == 0);
    CHECK(sbx_ft8pick_choose("W9XYZ", -20, SBX_FT8PICK_CQ, worked, NULL, &c) == 1);
    CHECK(c.kind == SBX_FT8PICK_CALLING_ME && !strcmp(c.call, "K4JKL") && c.tx_odd == 0);
    /* No worked callback, CQs off: only the caller. */
    CHECK(sbx_ft8pick_choose("W9XYZ", -20, 0, NULL, NULL, &c) == 1 && c.index == 3);
    int f = sbx_ft8pick_clear_freq(200, 2800, 20);
    CHECK(f >= 1670 && f <= 2750);
    sbx_ft8pick_clear();
    CHECK(sbx_ft8pick_choose("W9XYZ", -20, SBX_FT8PICK_CQ, worked, NULL, &c) == 0);
    for (int i = 0; i < 64; i++) CHECK(sbx_ft8pick_add("CQ K1ABC FN31", 0, 1000, 0) == 0);
    CHECK(sbx_ft8pick_add("CQ K1ABC FN31", 0, 1000, 0) == -1);
    CHECK(sbx_ft8pick_add("THIS TEXT IS FAR TOO LONG TO BE AN FT8 MESSAGE", 0, 1000, 0) == -1);

    if (fails) { printf("test_ft8pick: %d failed\n", fails); return 1; }
    printf("test_ft8pick: ok\n");
    return 0;
}
