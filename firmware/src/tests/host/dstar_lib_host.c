/* The host tests' stand-in for the library's D-STAR header
 * (shackbox_dstar.h sbx_dstar_header), for the tests that build
 * modes/dstar.c (test_dv_area, test_dstar_pos): it makes no header, so
 * dstar_tx_start sends the simplex CQ header it always did. The library's
 * own tests cover the real one. */
#include <stdint.h>
#include "shackbox_dstar.h"

int sbx_dstar_header(const char *my, const char *suffix, const char *ur, const char *rpt1, const char *rpt2,
                     uint8_t *out)
{
    (void)my, (void)suffix, (void)ur, (void)rpt1, (void)rpt2, (void)out;
    return 0;
}
