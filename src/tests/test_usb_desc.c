/* drivers/usb_desc.c: the USB descriptors usb.c sends. Without the CI-V
 * port they are byte for byte what the firmware always sent (the console
 * alone; tools/ic705_update.py finds it as before); with it, two CDC-ACM
 * functions, each a well-formed interface association, the console's
 * interfaces and endpoints unchanged and the CI-V port's on endpoints of
 * its own, every length and count consistent, and names that tell the two
 * apart. What the RZ/A1H's USB0 does with them is for the radio
 * (docs/CIV.md). */
#include "host.h"
#include "../drivers/usb_desc.c"

/* the firmware's descriptors before the CI-V port, as they were in usb.c */
static const uint8_t old_dev[18] = {
    18, 1, 0x00, 0x02, 0xEF, 0x02, 0x01, 64, 0x09, 0x12, 0x01, 0x00, 0x00, 0x01, 1, 2, 0, 1,
};
static const uint8_t old_cfg[75] = {
    9, 2, 75, 0, 2, 1, 0, 0xC0, 50,
    8, 11, 0, 2, 2, 2, 1, 0,
    9, 4, 0, 0, 1, 2, 2, 1, 0,
    5, 0x24, 0x00, 0x10, 0x01,
    5, 0x24, 0x01, 0x00, 1,
    4, 0x24, 0x02, 0x02,
    5, 0x24, 0x06, 0, 1,
    7, 5, 0x83, 3, 8, 0, 16,
    9, 4, 1, 0, 2, 0x0A, 0, 0, 0,
    7, 5, 0x01, 2, 64, 0, 0,
    7, 5, 0x82, 2, 64, 0, 0,
};

static int same_bytes(const uint8_t *a, const uint8_t *b, int n)
{
    for (int i = 0; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void test_as_before(void)
{
    int len;
    const uint8_t *cfg = usb_desc_config(0, &len);

    CHECK(same_bytes(usb_desc_device(0), old_dev, 18));
    CHECK_EQ(len, 75);
    CHECK(same_bytes(cfg, old_cfg, 75));
    CHECK_STR(usb_desc_string(0, 1), "IC-705 homebrew");
    CHECK_STR(usb_desc_string(0, 2), "IC-705 SD boot");
    CHECK(usb_desc_string(0, 0) == 0);
    CHECK(usb_desc_string(0, 3) == 0);  /* none but those two, as before */
    CHECK(usb_desc_string(0, 4) == 0);
    CHECK(usb_desc_string(0, 255) == 0);
    CHECK(usb_desc_string(0, -1) == 0);
}

/* walk a configuration: every descriptor's length inside it, the counts
 * and associations as they say; the endpoints of each interface */
static void test_with_civ(void)
{
    int len, n_if = 0, n_iad = 0, cur_if = -1;
    const uint8_t *d = usb_desc_config(1, &len);
    const uint8_t *dev = usb_desc_device(1);
    int ep_if[16], seen_ep[256] = { 0 };
    int iad_first[4], iad_count[4], iad_name[4];
    int union_ctl[4], union_data[4], n_union = 0, cm_data[4], n_cm = 0;

    for (int i = 0; i < 16; i++)
        ep_if[i] = -1;
    /* the device: as before but its release (1.01) */
    CHECK(same_bytes(dev, old_dev, 12));
    CHECK_EQ(dev[12], 0x01);
    CHECK_EQ(dev[13], 0x01);
    CHECK(same_bytes(dev + 14, old_dev + 14, 4));

    CHECK_EQ(len, 9 + 2 * 66);
    CHECK_EQ(d[0], 9);
    CHECK_EQ(d[1], 2);
    CHECK_EQ(d[2] | d[3] << 8, len);
    CHECK_EQ(d[4], 4);                  /* four interfaces */
    CHECK_EQ(d[5], 1);
    CHECK(len <= 255);                  /* dcp_send sends up to what is asked: < 256 */
    for (int at = 9; at < len; ) {
        int l = d[at], t = d[at + 1];

        CHECK(l >= 2 && at + l <= len);
        if (l < 2 || at + l > len)
            return;
        if (t == 11) {                  /* IAD */
            CHECK_EQ(l, 8);
            iad_first[n_iad] = d[at + 2];
            iad_count[n_iad] = d[at + 3];
            CHECK(d[at + 4] == 2 && d[at + 5] == 2 && d[at + 6] == 1);  /* CDC ACM */
            iad_name[n_iad] = d[at + 7];
            n_iad++;
        } else if (t == 4) {            /* interface */
            CHECK_EQ(l, 9);
            cur_if = d[at + 2];
            CHECK_EQ(cur_if, n_if);     /* in order, from 0 */
            n_if++;
            if (cur_if % 2 == 0) {      /* communication: one endpoint */
                CHECK(d[at + 4] == 1 && d[at + 5] == 2 && d[at + 6] == 2 && d[at + 7] == 1);
            } else {                    /* data: two */
                CHECK(d[at + 4] == 2 && d[at + 5] == 0x0A);
            }
        } else if (t == 0x24) {         /* CDC functional */
            if (d[at + 2] == 0x06) {
                union_ctl[n_union] = d[at + 3];
                union_data[n_union++] = d[at + 4];
            } else if (d[at + 2] == 0x01) {
                cm_data[n_cm++] = d[at + 4];
            }
        } else if (t == 5) {            /* endpoint */
            int ep = d[at + 2];

            CHECK_EQ(l, 7);
            CHECK(!seen_ep[ep]);        /* each once */
            seen_ep[ep] = 1;
            ep_if[ep & 15] = cur_if;
            if (cur_if % 2 == 0) {
                CHECK(d[at + 3] == 3 && (ep & 0x80));                   /* interrupt IN */
            } else {
                CHECK(d[at + 3] == 2 && (d[at + 4] | d[at + 5] << 8) == 64);    /* bulk, 64 */
            }
        } else {
            CHECK(0);                   /* nothing else in it */
        }
        at += l;
    }
    CHECK_EQ(n_if, 4);
    CHECK_EQ(n_iad, 2);
    CHECK_EQ(n_union, 2);
    CHECK_EQ(n_cm, 2);
    for (int k = 0; k < 2 && k < n_iad; k++) {
        CHECK_EQ(iad_first[k], 2 * k);
        CHECK_EQ(iad_count[k], 2);
        CHECK_EQ(union_ctl[k], 2 * k);
        CHECK_EQ(union_data[k], 2 * k + 1);
        CHECK_EQ(cm_data[k], 2 * k + 1);
        CHECK(usb_desc_string(1, iad_name[k]) != 0);
    }
    CHECK_STR(usb_desc_string(1, iad_name[0]), "ShackBox console");
    CHECK_STR(usb_desc_string(1, iad_name[1]), "ShackBox CI-V");
    /* the console where it always was: EP 01, 82, 83 on interfaces 0-1 */
    CHECK_EQ(ep_if[1], 1);
    CHECK_EQ(ep_if[2], 1);
    CHECK_EQ(ep_if[3], 0);
    CHECK(seen_ep[USB_EP_OUT] && seen_ep[USB_EP_IN] && seen_ep[USB_EP_NOTE]);
    /* the CI-V port's own: 04, 85, 86 on 2-3 */
    CHECK(seen_ep[USB_EP_OUT2] && seen_ep[USB_EP_IN2] && seen_ep[USB_EP_NOTE2]);
    CHECK_EQ(ep_if[USB_EP_OUT2 & 15], USB_CIV_IF + 1);
    CHECK_EQ(ep_if[USB_EP_IN2 & 15], USB_CIV_IF + 1);
    CHECK_EQ(ep_if[USB_EP_NOTE2 & 15], USB_CIV_IF);
    /* the same strings as before at 1 and 2 */
    CHECK_STR(usb_desc_string(1, 1), "IC-705 homebrew");
    CHECK_STR(usb_desc_string(1, 2), "IC-705 SD boot");
    CHECK(usb_desc_string(1, 5) == 0);
    for (int i = 1; i <= 4; i++) {      /* each fits string_desc's 32 characters */
        int n = 0;

        while (usb_desc_string(1, i)[n])
            n++;
        CHECK(n <= 32);
    }
}

int main(void)
{
    test_as_before();
    test_with_civ();
    return check_done("test_usb_desc");
}
