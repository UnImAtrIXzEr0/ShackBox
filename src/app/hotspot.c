/* MENU > HOTSPOT: see hotspot.h. This first step is the page only: the
 * reflector, module and host are chosen and saved; LINK is not acted on
 * yet (no network code), and nothing transmits. */
#include "FreeRTOS.h"
#include "task.h"
#include "lib.h"
#include "settings.h"
#include "dextra.h"
#include "hotspot.h"

static volatile uint32_t changes = 1;

void hotspot_open(void)
{
}

void hotspot_link(int on)
{
    (void)on;
    changes++;
}

void hotspot_status(struct hs_status *s)
{
    struct settings st;

    memset(s, 0, sizeof *s);
    settings_get(&st);
    memcpy(s->ref, st.hs_ref, sizeof s->ref - 1);
    s->mod = st.hs_mod >= 'A' && st.hs_mod <= 'Z' ? (char)st.hs_mod : 'A';
    memcpy(s->host, st.hs_host, sizeof s->host - 1);
    s->link = HS_OFF;
    s->why = "the network link comes next";
    s->started = 1;
    s->changes = changes;
}

void hotspot_off_wait(uint32_t ms)
{
    (void)ms;
}

const char *hotspot_set_ref(const char *ref)
{
    struct settings s;
    char r[DEXTRA_REF_LEN + 1];

    if (dextra_ref(ref, r))
        return "XRF and three digits";
    settings_get(&s);
    memset(s.hs_ref, 0, sizeof s.hs_ref);
    memcpy(s.hs_ref, r, DEXTRA_REF_LEN);
    settings_set(&s);
    changes++;
    return 0;
}

void hotspot_next_module(void)
{
    struct settings s;

    settings_get(&s);
    s.hs_mod = s.hs_mod >= 'A' && s.hs_mod < 'Z' ? s.hs_mod + 1 : s.hs_mod == 'Z' ? 'A' : 'B';
    settings_set(&s);
    changes++;
}

const char *hotspot_set_host(const char *host)
{
    struct settings s;

    if (host[0] && !dextra_host_ok(host))
        return "letters, digits, '.', '-'";
    settings_get(&s);
    memset(s.hs_host, 0, sizeof s.hs_host);
    memcpy(s.hs_host, host, strlen(host));
    settings_set(&s);
    changes++;
    return 0;
}

int cmd_hotspot(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return 0;
}
