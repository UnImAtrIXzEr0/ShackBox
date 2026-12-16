/*
 * UNI-T UT60BT / UT161 ("iDMM" over an ISSC transparent UART): command
 * frames, a resynchronising frame assembler and the GET-NAME / GET-DATA
 * handshake as a small state machine. From the libreble/multimeter
 * protocol notes (MIT); see docs/PROVENANCE.md. Untested on a real meter.
 *
 * Frame: AB CD len payload[len-2] sumH sumL, total len + 3 bytes, where
 * the 16-bit big-endian sum covers every byte before it.
 *
 * SPDX-License-Identifier: MIT
 */
#include "dmm_core.h"

#include <string.h>

size_t dmm_unit_cmd(uint8_t cmd, uint8_t out[6])
{
    if (!out)
        return 0;
    out[0] = 0xAB;
    out[1] = 0xCD;
    out[2] = 0x03;
    out[3] = cmd;
    uint16_t s = (uint16_t)(0xAB + 0xCD + 0x03 + cmd);
    out[4] = (uint8_t)(s >> 8);
    out[5] = (uint8_t)(s & 0xFF);
    return 6;
}

void dmm_unit_rx_init(dmm_unit_rx_t *rx)
{
    if (rx)
        rx->len = 0;
}

static void drop(dmm_unit_rx_t *rx, size_t k)
{
    if (k >= rx->len) {
        rx->len = 0;
        return;
    }
    memmove(rx->buf, rx->buf + k, rx->len - k);
    rx->len -= k;
}

/* Smallest frame: AB CD 03 x sumH sumL. */
#define MIN_LEN_FIELD 3u

static void process(dmm_unit_rx_t *rx, dmm_unit_frame_cb cb, void *ctx)
{
    for (;;) {
        if (rx->len == 0)
            return;
        if (rx->buf[0] != 0xAB) {
            drop(rx, 1);
            continue;
        }
        if (rx->len < 2)
            return;
        if (rx->buf[1] != 0xCD) {
            drop(rx, 1);
            continue;
        }
        if (rx->len < 3)
            return;
        size_t total = (size_t)rx->buf[2] + 3u;
        if (rx->buf[2] < MIN_LEN_FIELD || total > DMM_UNIT_RX_CAP) {
            drop(rx, 1);
            continue;
        }
        if (rx->len < total)
            return;
        uint16_t s = 0;
        for (size_t i = 0; i < total - 2; i++)
            s = (uint16_t)(s + rx->buf[i]);
        uint16_t want = (uint16_t)((rx->buf[total - 2] << 8) | rx->buf[total - 1]);
        if (s != want) {
            drop(rx, 1); /* resync on the next AB CD */
            continue;
        }
        if (cb) {
            dmm_unit_kind_t kind = (total == DMM_UNIT_DATA_LEN)
                                       ? DMM_UNIT_DATA
                                       : DMM_UNIT_OTHER;
            cb(ctx, kind, rx->buf, total);
        }
        drop(rx, total);
    }
}

void dmm_unit_rx_feed(dmm_unit_rx_t *rx, const uint8_t *data, size_t n,
                      dmm_unit_frame_cb cb, void *ctx)
{
    if (!rx || (!data && n))
        return;
    if (rx->len > DMM_UNIT_RX_CAP)
        rx->len = 0; /* corrupted state: start clean */
    for (size_t i = 0; i < n; i++) {
        if (rx->len == DMM_UNIT_RX_CAP)
            drop(rx, 1); /* cannot happen after process(); kept as a guard */
        rx->buf[rx->len++] = data[i];
        process(rx, cb, ctx);
    }
}

/* ---- Handshake ---------------------------------------------------------- */

void dmm_unit_hs_init(dmm_unit_hs_t *hs)
{
    if (!hs)
        return;
    hs->state = DMM_HS_IDLE;
    hs->tries = 0;
    hs->since = 0;
}

dmm_hs_action_t dmm_unit_hs_start(dmm_unit_hs_t *hs, uint32_t now_ms)
{
    if (!hs)
        return DMM_HS_ACT_NONE;
    hs->state = DMM_HS_WAIT_NAME;
    hs->tries = 1;
    hs->since = now_ms;
    return DMM_HS_ACT_SEND_NAME;
}

dmm_hs_action_t dmm_unit_hs_frame(dmm_unit_hs_t *hs, dmm_unit_kind_t kind,
                                  uint32_t now_ms)
{
    if (!hs || hs->state == DMM_HS_IDLE || hs->state == DMM_HS_FAILED)
        return DMM_HS_ACT_NONE;
    if (kind == DMM_UNIT_DATA) {
        hs->state = DMM_HS_STREAMING;
        hs->tries = 0;
        hs->since = now_ms;
        return DMM_HS_ACT_NONE;
    }
    if (hs->state == DMM_HS_WAIT_NAME) {
        /* any other valid frame while waiting is taken as the name reply */
        hs->state = DMM_HS_WAIT_DATA;
        hs->tries = 1;
        hs->since = now_ms;
        return DMM_HS_ACT_SEND_DATA;
    }
    return DMM_HS_ACT_NONE;
}

dmm_hs_action_t dmm_unit_hs_tick(dmm_unit_hs_t *hs, uint32_t now_ms)
{
    if (!hs)
        return DMM_HS_ACT_NONE;
    uint32_t age = now_ms - hs->since; /* wraps correctly */
    switch (hs->state) {
    case DMM_HS_WAIT_NAME:
        if (age < DMM_HS_NAME_TIMEOUT_MS)
            return DMM_HS_ACT_NONE;
        if (hs->tries < DMM_HS_NAME_TRIES) {
            hs->tries++;
            hs->since = now_ms;
            return DMM_HS_ACT_SEND_NAME;
        }
        hs->state = DMM_HS_FAILED;
        return DMM_HS_ACT_GIVE_UP;
    case DMM_HS_WAIT_DATA:
        if (age < DMM_HS_DATA_TIMEOUT_MS)
            return DMM_HS_ACT_NONE;
        if (hs->tries < DMM_HS_DATA_TRIES) {
            hs->tries++;
            hs->since = now_ms;
            return DMM_HS_ACT_SEND_DATA;
        }
        hs->state = DMM_HS_FAILED;
        return DMM_HS_ACT_GIVE_UP;
    case DMM_HS_STREAMING:
        /* Data stopped: ask again (our own choice, not from a source). */
        if (age < DMM_HS_RESEND_IDLE_MS)
            return DMM_HS_ACT_NONE;
        hs->state = DMM_HS_WAIT_DATA;
        hs->tries = 1;
        hs->since = now_ms;
        return DMM_HS_ACT_SEND_DATA;
    default:
        return DMM_HS_ACT_NONE;
    }
}
