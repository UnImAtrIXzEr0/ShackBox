/* The CI-V port on the USB cable (civ_usb.h, docs/CIV.md). */
#include "civ.h"
#include "civ_usb.h"
#define LOG_TAG "civ"
#include "log.h"
#include "usb.h"

static struct civ civ;
static int on;                          /* the port as usb_init() was told */
static volatile int asked = -1;         /* civ_usb_ask: -1 nothing */
static volatile int new_addr = -1;      /* civ_usb_addr: -1 nothing */

static int to_pc(const void *p, int n)
{
    return usb_civ_write(p, n);
}

int civ_usb_on_of(int saved)
{
    return saved == CIV_USB_ON;
}

void civ_usb_load(const struct settings *s)
{
    on = civ_usb_on_of(s->civ_usb);
    civ_init(&civ, civ_addr_of(s->civ_addr), to_pc);
    usb_civ_enable(on);
}

void civ_usb_ask(int want)
{
    asked = want != 0;
}

void civ_usb_addr(uint8_t addr)
{
    new_addr = addr;
}

void civ_usb_poll(void)
{
    uint8_t b[64];
    int n, a = asked, ad = new_addr;

    if (ad >= 0) {
        new_addr = -1;
        civ.addr = civ_addr_of(ad);
    }
    if (a >= 0) {
        asked = -1;
        if (a != on) {                  /* the host must see the new layout */
            on = a;
            LOGI("CI-V USB %s: USB detached and attached again", on ? "ON" : "OFF");
            usb_stop();
            usb_civ_enable(on);
            usb_init();
            civ_init(&civ, civ.addr, to_pc);
        }
    }
    if (!on)
        return;
    for (int k = 0; k < 4 && (n = usb_civ_read(b, sizeof b)) > 0; k++)
        civ_feed(&civ, b, n);
}

int civ_usb_state(uint8_t *addr, uint32_t *frames, uint32_t *ng)
{
    *addr = civ.addr;
    *frames = civ.stats.frames;
    *ng = civ.stats.ng;
    return on;
}
