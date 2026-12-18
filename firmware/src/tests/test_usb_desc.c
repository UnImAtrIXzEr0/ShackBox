/* drivers/usb_desc.c: the USB descriptors usb.c sends. Without the CI-V
 * port and USB audio they are byte for byte what the firmware always sent
 * (the console alone; tools/ic705_update.py finds it as before), and with
 * the CI-V port alone byte for byte what it sent before USB audio; with
 * USB audio, the console (and the CI-V port) as before and a USB Audio
 * 1.0 function after them: its IAD, the audio control interface's
 * terminals and their lengths, the streaming interface's two settings,
 * the format, and one endpoint, isochronous IN: nothing from the PC to
 * the radio. With the CI-V port, two CDC-ACM
 * functions, each a well-formed interface association, the console's
 * interfaces and endpoints unchanged and the CI-V port's on endpoints of
 * its own, every length and count consistent, and names that tell the two
 * apart. What the RZ/A1H's USB0 does with them is for the radio
 * (docs/CIV.md). */
#include "host.h"
#include "../drivers/usb_desc.c"
#include "../app/uac_rate.h"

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

/* the CI-V port's configuration as it was before USB audio (141 bytes) */
static const uint8_t civ_cfg[141] = {
    0x09, 0x02, 0x8D, 0x00, 0x04, 0x01, 0x00, 0xC0, 0x32, 0x08, 0x0B, 0x00,
    0x02, 0x02, 0x02, 0x01, 0x03, 0x09, 0x04, 0x00, 0x00, 0x01, 0x02, 0x02,
    0x01, 0x03, 0x05, 0x24, 0x00, 0x10, 0x01, 0x05, 0x24, 0x01, 0x00, 0x01,
    0x04, 0x24, 0x02, 0x02, 0x05, 0x24, 0x06, 0x00, 0x01, 0x07, 0x05, 0x83,
    0x03, 0x08, 0x00, 0x10, 0x09, 0x04, 0x01, 0x00, 0x02, 0x0A, 0x00, 0x00,
    0x00, 0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x00, 0x07, 0x05, 0x82, 0x02,
    0x40, 0x00, 0x00, 0x08, 0x0B, 0x02, 0x02, 0x02, 0x02, 0x01, 0x04, 0x09,
    0x04, 0x02, 0x00, 0x01, 0x02, 0x02, 0x01, 0x04, 0x05, 0x24, 0x00, 0x10,
    0x01, 0x05, 0x24, 0x01, 0x00, 0x03, 0x04, 0x24, 0x02, 0x02, 0x05, 0x24,
    0x06, 0x02, 0x03, 0x07, 0x05, 0x86, 0x03, 0x08, 0x00, 0x10, 0x09, 0x04,
    0x03, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00, 0x07, 0x05, 0x04, 0x02, 0x40,
    0x00, 0x00, 0x07, 0x05, 0x85, 0x02, 0x40, 0x00, 0x00,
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
    CHECK(usb_desc_string(0, 5) == 0);  /* not the audio's either */
    /* the flags beyond the two: nothing new */
    CHECK(usb_desc_device(4) == usb_desc_device(0));
    CHECK(usb_desc_config(4, &len) == cfg);
}

/* the CI-V port alone: the bytes it had before USB audio */
static void test_civ_as_before(void)
{
    int len;
    const uint8_t *cfg = usb_desc_config(USB_DESC_CIV, &len);

    CHECK_EQ(len, 141);
    CHECK(same_bytes(cfg, civ_cfg, 141));
    CHECK_EQ(usb_desc_device(USB_DESC_CIV)[12], 0x01);
    CHECK(usb_desc_string(USB_DESC_CIV, 5) == 0);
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

/* USB audio, with or without the CI-V port (@flags) */
static void test_with_audio(int flags)
{
    int len, at, n_if = 0, n_iad = 0, cur_if = -1, cur_alt = 0, n_iso = 0, n_it = 0, n_ot = 0;
    const uint8_t *d = usb_desc_config(flags, &len);
    const uint8_t *dev = usb_desc_device(flags);
    const uint8_t *before;
    int before_len, civ = flags & USB_DESC_CIV;
    int a = usb_audio_if(flags);        /* audio control; a + 1 streaming */
    int ac_total = -1, ac_sum = 0, ac_at = -1, as_eps[2] = { -1, -1 };
    int seen_ep[256] = { 0 }, if_seen[16] = { 0 };
    int it_type = -1, ot_type = -1, ot_src = -1, as_link = -1, fmt_ok = 0, rate = -1;

    /* the device: as before but its release (1.02, 1.03) */
    CHECK(same_bytes(dev, old_dev, 12));
    CHECK_EQ(dev[12], civ ? 0x03 : 0x02);
    CHECK_EQ(dev[13], 0x01);
    CHECK(same_bytes(dev + 14, old_dev + 14, 4));

    /* the serial ports' bytes exactly as with the CI-V port alone (the
     * console first, named; then the CI-V port), then the audio function,
     * 99 bytes */
    before = usb_desc_config(USB_DESC_CIV, &before_len);
    CHECK_EQ(before_len, 141);
    CHECK_EQ(len, (civ ? 141 : 75) + 99);
    CHECK(len <= 255);
    CHECK_EQ(d[0], 9);
    CHECK_EQ(d[1], 2);
    CHECK_EQ(d[2] | d[3] << 8, len);
    CHECK_EQ(d[4], civ ? 6 : 4);        /* interfaces */
    CHECK(same_bytes(d + 5, before + 5, 4));
    CHECK(same_bytes(d + 9, before + 9, civ ? 132 : 66));  /* the console (and the CI-V port) */
    CHECK_EQ(a, civ ? 4 : 2);

    for (at = 9; at < len; ) {
        int l = d[at], t = d[at + 1];
        int in_audio = cur_if == a || cur_if == a + 1;

        CHECK(l >= 2 && at + l <= len);
        if (l < 2 || at + l > len)
            return;
        if (t == 11) {                  /* IAD */
            CHECK_EQ(l, 8);
            if (d[at + 2] == a) {
                CHECK_EQ(d[at + 3], 2);
                CHECK(d[at + 4] == 1 && d[at + 5] == 1 && d[at + 6] == 0);     /* audio */
                CHECK_STR(usb_desc_string(flags, d[at + 7]), "ShackBox RX audio");
            } else {
                CHECK(d[at + 4] == 2 && d[at + 5] == 2 && d[at + 6] == 1);     /* CDC ACM */
                CHECK(usb_desc_string(flags, d[at + 7]) != 0);
            }
            n_iad++;
        } else if (t == 4) {            /* interface */
            CHECK_EQ(l, 9);
            cur_if = d[at + 2];
            cur_alt = d[at + 3];
            CHECK(cur_if < 16);
            if (cur_if >= 16)
                return;
            if (!if_seen[cur_if]) {
                CHECK_EQ(cur_if, n_if); /* in order, from 0 */
                n_if++;
            }
            if_seen[cur_if] = 1;
            if (cur_if == a) {          /* audio control, no endpoint */
                CHECK_EQ(cur_alt, 0);
                CHECK(d[at + 4] == 0 && d[at + 5] == 1 && d[at + 6] == 1 && d[at + 7] == 0);
                ac_at = at;
            } else if (cur_if == a + 1) {   /* audio streaming: 0 idle, 1 streaming */
                CHECK(cur_alt == 0 || cur_alt == 1);
                CHECK(d[at + 5] == 1 && d[at + 6] == 2 && d[at + 7] == 0);
                CHECK_EQ(d[at + 4], cur_alt);
                if (cur_alt < 2)
                    as_eps[cur_alt] = d[at + 4];
            } else {
                CHECK_EQ(cur_alt, 0);
            }
        } else if (t == 0x24 && cur_if == a) {      /* audio control, class-specific */
            ac_sum += l;
            if (d[at + 2] == 1) {       /* header */
                CHECK_EQ(l, 9);
                CHECK_EQ(d[at + 3] | d[at + 4] << 8, 0x0100);
                ac_total = d[at + 5] | d[at + 6] << 8;
                CHECK_EQ(d[at + 7], 1);
                CHECK_EQ(d[at + 8], a + 1);
            } else if (d[at + 2] == 2) {    /* input terminal */
                CHECK_EQ(l, 12);
                CHECK_EQ(d[at + 3], 1);
                it_type = d[at + 4] | d[at + 5] << 8;
                CHECK_EQ(d[at + 7], 1);     /* one channel */
                n_it++;
            } else if (d[at + 2] == 3) {    /* output terminal */
                CHECK_EQ(l, 9);
                CHECK_EQ(d[at + 3], 2);
                ot_type = d[at + 4] | d[at + 5] << 8;
                ot_src = d[at + 7];
                n_ot++;
            } else {
                CHECK(0);               /* no unit, nothing else */
            }
        } else if (t == 0x24 && cur_if == a + 1) {  /* audio streaming, class-specific */
            CHECK_EQ(cur_alt, 1);
            if (d[at + 2] == 1) {       /* general */
                CHECK_EQ(l, 7);
                as_link = d[at + 3];
                CHECK_EQ(d[at + 5] | d[at + 6] << 8, 0x0001);     /* PCM */
            } else if (d[at + 2] == 2) {    /* format type I */
                CHECK_EQ(l, 11);
                fmt_ok = d[at + 3] == 1 && d[at + 4] == 1 && d[at + 5] == 2 && d[at + 6] == 16 && d[at + 7] == 1;
                rate = d[at + 8] | d[at + 9] << 8 | d[at + 10] << 16;
            } else {
                CHECK(0);
            }
        } else if (t == 0x24) {         /* CDC functional: the serial ports' */
            CHECK(!in_audio && cur_if < a);
        } else if (t == 5) {            /* endpoint */
            int ep = d[at + 2], maxp = d[at + 4] | d[at + 5] << 8;

            CHECK(!seen_ep[ep]);        /* each once */
            seen_ep[ep] = 1;
            if ((d[at + 3] & 3) == 1) { /* isochronous: the audio's alone */
                n_iso++;
                CHECK(cur_if == a + 1 && cur_alt == 1);
                CHECK_EQ(l, 9);
                CHECK(ep & 0x80);       /* IN: to the PC, never from it */
                CHECK_EQ(ep, USB_EP_AUDIO);
                CHECK_EQ(d[at + 3], 0x05);  /* asynchronous: the radio's clock */
                CHECK_EQ(maxp, USB_AUDIO_MAXP);
                CHECK_EQ(d[at + 6], 1);     /* every frame */
                CHECK(d[at + 7] == 0 && d[at + 8] == 0);
                CHECK(at + l + 7 <= len && d[at + l] == 7 && d[at + l + 1] == 0x25 && d[at + l + 2] == 1);
            } else {
                CHECK_EQ(l, 7);
                CHECK(cur_if < a);      /* the serial ports' */
            }
        } else if (t == 0x25) {         /* class-specific endpoint: the audio's */
            CHECK_EQ(l, 7);
            CHECK(cur_if == a + 1 && cur_alt == 1);
            CHECK_EQ(d[at + 3], 0);     /* no controls: nothing to set from the PC */
        } else {
            CHECK(0);                   /* nothing else in it */
        }
        at += l;
    }
    CHECK_EQ(at, len);
    CHECK_EQ(n_if, civ ? 6 : 4);
    CHECK_EQ(n_iad, civ ? 3 : 2);
    CHECK(ac_at > 0);
    CHECK_EQ(ac_total, ac_sum);
    CHECK_EQ(ac_total, 30);
    /* the one path: the receiver's audio (an input terminal that is not the
     * USB stream) to the USB stream (an output terminal); none the other
     * way, no speaker */
    CHECK_EQ(n_it, 1);
    CHECK_EQ(n_ot, 1);
    CHECK_EQ(it_type, 0x0201);
    CHECK(it_type != 0x0101);
    CHECK_EQ(ot_type, 0x0101);
    CHECK_EQ(ot_src, 1);
    CHECK_EQ(as_link, 2);
    CHECK(fmt_ok);
    CHECK_EQ(rate, USB_AUDIO_RATE);
    CHECK_EQ(rate, UAC_RATE);
    CHECK_EQ(USB_AUDIO_MAXP, UAC_MAX_BYTES);
    CHECK_EQ(as_eps[0], 0);
    CHECK_EQ(as_eps[1], 1);
    CHECK_EQ(n_iso, 1);
    /* no OUT endpoint but the serial ports' bulk ones: none for audio */
    for (int ep = 1; ep < 16; ep++)
        if (seen_ep[ep])
            CHECK(ep == (USB_EP_OUT & 15) || (civ && ep == (USB_EP_OUT2 & 15)));
    CHECK(seen_ep[USB_EP_OUT] && seen_ep[USB_EP_IN] && seen_ep[USB_EP_NOTE]);
    CHECK_EQ(!!seen_ep[USB_EP_OUT2], !!civ);
    CHECK_EQ(!!seen_ep[USB_EP_IN2], !!civ);
    /* the strings */
    CHECK_STR(usb_desc_string(flags, 1), "IC-705 homebrew");
    CHECK_STR(usb_desc_string(flags, 2), "IC-705 SD boot");
    CHECK_STR(usb_desc_string(flags, 3), "ShackBox console");
    CHECK_STR(usb_desc_string(flags, 5), "ShackBox RX audio");
    CHECK(civ ? usb_desc_string(flags, 4) != 0 : usb_desc_string(flags, 4) == 0);
    CHECK(usb_desc_string(flags, 6) == 0);
    for (int i = 1; i <= 5; i++) {      /* each fits string_desc's 32 characters */
        const char *t = usb_desc_string(flags, i);
        int n = 0;

        while (t && t[n])
            n++;
        CHECK(n <= 32);
    }
}

int main(void)
{
    test_as_before();
    test_civ_as_before();
    test_with_civ();
    test_with_audio(USB_DESC_AUDIO);
    test_with_audio(USB_DESC_CIV | USB_DESC_AUDIO);
    return check_done("test_usb_desc");
}
