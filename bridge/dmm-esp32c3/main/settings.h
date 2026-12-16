/*
 * Bridge settings: defaults from Kconfig (sdkconfig.defaults), overridden
 * by values saved in NVS with the serial console's `set` command.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

typedef struct {
    char sta_ssid[33];  /* empty: no STA, go straight to the AP */
    char sta_pass[65];
    char ap_pass[65];   /* WPA2, 8..63 characters */
    char meter_mac[18]; /* "aa:bb:cc:dd:ee:ff" or empty for any known meter */
} bridge_settings_t;

void settings_load(bridge_settings_t *cfg);
/* Start the serial console (REPL) with help, config, set, unset, restart. */
void settings_console_start(void);
