/*
 * BLE central (NimBLE): scan for a known meter, connect, find its
 * notify characteristic, subscribe, run the UNI-T handshake when needed,
 * feed every notification to the hub, and start over when the link drops.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "settings.h"

void ble_meter_start(const bridge_settings_t *cfg);
