/* Host check of the CMS telnet route through the C interface, the way the
 * firmware's TCP client would drive it: a fake CMS's prompts and B2F
 * lines (written here from wl2k-go's telnet dialer and Winlink's FAQ),
 * an empty outbox and a made-up password (the word from wl2k-go's
 * secure-login test vector). Also a refused login.
 *   make -C crates/shackbox-ffi/c test */
#include <stdio.h>
#include <string.h>
#include "shackbox_winlink.h"

static int ob_len(void *c) { (void)c; return 0; }
static int ob_info(void *c, int i, struct sbx_wl_out_info *o) { (void)c; (void)i; (void)o; return 0; }
static int ob_read(void *c, const char *m, uint32_t off, uint8_t *b, int cap)
{ (void)c; (void)m; (void)off; (void)b; (void)cap; return 0; }
static void ob_result(void *c, const char *m, int r) { (void)c; (void)m; (void)r; }
static int ib_offer(void *c, const char *m, uint32_t s, uint32_t cs, uint32_t *r)
{ (void)c; (void)m; (void)s; (void)cs; (void)r; return SBX_WL_DEFER; }
static int ib_write(void *c, const char *m, uint32_t off, const uint8_t *d, int n)
{ (void)c; (void)m; (void)off; (void)d; (void)n; return 0; }
static int ib_read(void *c, const char *m, uint32_t off, uint8_t *b, int cap)
{ (void)c; (void)m; (void)off; (void)b; (void)cap; return 0; }
static void ib_done(void *c, const char *m, int ok) { (void)c; (void)m; (void)ok; }
static int asked;
static int pw(void *c, const char *call, char *out, int cap)
{
    (void)c;
    asked++;
    if (strcmp(call, "N0CALL") || cap < 7) return 0;
    memcpy(out, "FOOBAR", 6);
    return 6;
}

static char txb[2048]; static int txn;
static void pump(void)
{
    int n;
    while ((n = sbx_wlcms_tx((uint8_t *)txb + txn, 23)) > 0) txn += n;
    txb[txn] = 0;
}
static void feed(const char *s) { sbx_wlcms_rx((const uint8_t *)s, (int)strlen(s)); pump(); }

#define CHECK(c, code) do { if (!(c)) { printf("FAIL wlcms %d: %s\n", code, #c); return code; } } while (0)

int main(void)
{
    struct sbx_wl_store_ops ops = { 0, ob_len, ob_info, ob_read, ob_result, ib_offer, ib_write, ib_read, ib_done, pw };
    sbx_wl_set_store(&ops);
    CHECK(sbx_wl_config(SBX_WL_CLIENT, "N0CALL", SBX_WLCMS_TARGET, "FN31", 0, 0) == 0, 1);
    CHECK(sbx_wlcms_begin("has space", 0) == -1, 2);
    CHECK(sbx_wlcms_begin(NULL, 5000) == 0, 3);
    CHECK(sbx_wlcms_state() == 1, 4);
    CHECK(strcmp(SBX_WLCMS_HOST, "cms.winlink.org") == 0 && SBX_WLCMS_PORT == 8772, 5);

    feed("Winlink CMS\r\nCallsign :\r\n");
    CHECK(strcmp(txb, "N0CALL\r") == 0, 6);
    txn = 0;
    feed("Password :\r\n[WL2K-5.0-B2FWIHJM$]\r;PQ: 23753528\rCMS>\r");
    CHECK(strncmp(txb, "CMSTelnet\r;FW: N0CALL\r[ShackBox-", 32) == 0, 7);
    CHECK(strstr(txb, ";PR: 72768415\r") != NULL, 8);
    CHECK(strstr(txb, "; WL2K DE N0CALL (FN31)\rFF\r") != NULL, 9);
    CHECK(strstr(txb, "FOOBAR") == NULL, 10);
    CHECK(asked == 1, 11);
    CHECK(sbx_wlcms_state() == 2 && sbx_wl_state() == 4, 12);
    feed("FQ\r");
    CHECK(sbx_wlcms_state() == 3, 13);
    CHECK(sbx_wlcms_login_error() == 0, 14);

    /* refused */
    CHECK(sbx_wl_config(SBX_WL_CLIENT, "N0CALL", SBX_WLCMS_TARGET, "", 0, 0) == 0, 20);
    CHECK(sbx_wlcms_begin(NULL, 0) == 0, 21);
    txn = 0;
    feed("Callsign :\r*** Telnet access code does not match - Disconnecting\r");
    CHECK(sbx_wlcms_state() == 4 && sbx_wlcms_login_error() == SBX_WLCMS_E_REFUSED, 22);
    char t[100];
    CHECK(sbx_wlcms_error_text(t, sizeof t) > 0 && strstr(t, "access code") != NULL, 23);

    /* no prompts: the login times out after 30 s */
    CHECK(sbx_wlcms_begin(NULL, 100) == 0, 30);
    sbx_wlcms_tick(100 + 29999, 1);
    CHECK(sbx_wlcms_state() == 1, 31);
    sbx_wlcms_tick(100 + 30000, 1);
    CHECK(sbx_wlcms_state() == 4 && sbx_wlcms_login_error() == SBX_WLCMS_E_TIMEOUT, 32);

    /* the connection closes during the mail session: the session says so */
    CHECK(sbx_wlcms_begin(NULL, 0) == 0, 40);
    feed("Callsign :\rPassword :\r");
    sbx_wlcms_link_lost();
    CHECK(sbx_wlcms_state() == 4 && sbx_wlcms_login_error() == 0 && sbx_wl_error() == SBX_WL_E_LINK_LOST, 41);

    printf("wlcms ok\n");
    return 0;
}
