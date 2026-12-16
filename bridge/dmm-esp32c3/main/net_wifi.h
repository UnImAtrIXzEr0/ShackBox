/*
 * Wi-Fi: join the configured network (STA); if none is set or it cannot be
 * joined within about 20 s, run our own access point "ShackBox-DMM" (WPA2,
 * 192.168.4.1) instead. Once in AP mode the bridge stays there until it is
 * restarted.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "settings.h"

void net_wifi_start(const bridge_settings_t *cfg);
