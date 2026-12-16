/*
 * Shared pieces of the ESP32-C3 bridge app: the reading hub (guarded by a
 * mutex, written by the BLE side, read by the TCP side) and a millisecond
 * clock.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdint.h>

#include "dmm_core.h"

#define BRIDGE_TCP_PORT 7060 /* fixed by the DMM1 protocol */

uint32_t bridge_now_ms(void);

/* Lock the hub and return it; call bridge_hub_unlock() soon after. */
dmm_hub_t *bridge_hub_lock(void);
void bridge_hub_unlock(void);
