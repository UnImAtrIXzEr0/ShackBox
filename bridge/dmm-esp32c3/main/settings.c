/*
 * Settings in NVS and the serial console commands that change them.
 * Changes take effect after `restart`.
 *
 * SPDX-License-Identifier: MIT
 */
#include "settings.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "cfg";
#define NVS_NS "dmm_cfg"

typedef struct {
    const char *key;
    const char *def;
    size_t off;
    size_t cap;
    int secret;
} key_t_;

static const key_t_ KEYS[] = {
    {"sta_ssid", CONFIG_DMM_STA_SSID, offsetof(bridge_settings_t, sta_ssid),
     sizeof(((bridge_settings_t *)0)->sta_ssid), 0},
    {"sta_pass", CONFIG_DMM_STA_PASSWORD, offsetof(bridge_settings_t, sta_pass),
     sizeof(((bridge_settings_t *)0)->sta_pass), 1},
    {"ap_pass", CONFIG_DMM_AP_PASSWORD, offsetof(bridge_settings_t, ap_pass),
     sizeof(((bridge_settings_t *)0)->ap_pass), 1},
    {"meter_mac", CONFIG_DMM_METER_MAC, offsetof(bridge_settings_t, meter_mac),
     sizeof(((bridge_settings_t *)0)->meter_mac), 0},
};
#define NKEYS (sizeof(KEYS) / sizeof(KEYS[0]))

void settings_load(bridge_settings_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    nvs_handle_t h = 0;
    int have = nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK;
    for (size_t i = 0; i < NKEYS; i++) {
        char *dst = (char *)cfg + KEYS[i].off;
        size_t len = KEYS[i].cap;
        if (!have || nvs_get_str(h, KEYS[i].key, dst, &len) != ESP_OK)
            snprintf(dst, KEYS[i].cap, "%s", KEYS[i].def);
        dst[KEYS[i].cap - 1] = 0;
    }
    if (have)
        nvs_close(h);
}

static const key_t_ *find_key(const char *k)
{
    for (size_t i = 0; i < NKEYS; i++)
        if (strcmp(KEYS[i].key, k) == 0)
            return &KEYS[i];
    return NULL;
}

static int valid_mac(const char *s)
{
    if (strlen(s) != 17)
        return 0;
    for (int i = 0; i < 17; i++) {
        if (i % 3 == 2) {
            if (s[i] != ':')
                return 0;
        } else if (!isxdigit((unsigned char)s[i])) {
            return 0;
        }
    }
    return 1;
}

/* Returns NULL if v is acceptable for key k, else the reason. */
static const char *check_value(const key_t_ *k, const char *v)
{
    size_t n = strlen(v);
    if (n >= k->cap)
        return "too long";
    if (strcmp(k->key, "ap_pass") == 0 && (n < 8 || n > 63))
        return "WPA2 needs 8 to 63 characters";
    if (strcmp(k->key, "sta_pass") == 0 && n != 0 && (n < 8 || n > 63))
        return "WPA2 needs 8 to 63 characters (or empty for an open network)";
    if (strcmp(k->key, "meter_mac") == 0 && n != 0 && !valid_mac(v))
        return "use aa:bb:cc:dd:ee:ff";
    return NULL;
}

static int cmd_config(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    bridge_settings_t cfg;
    settings_load(&cfg);
    for (size_t i = 0; i < NKEYS; i++) {
        const char *v = (const char *)&cfg + KEYS[i].off;
        if (KEYS[i].secret)
            printf("%-10s %s\n", KEYS[i].key, v[0] ? "(set)" : "(empty)");
        else
            printf("%-10s \"%s\"\n", KEYS[i].key, v);
    }
    printf("AP SSID    \"%s\" (192.168.4.1), TCP port 7060\n",
           CONFIG_DMM_AP_SSID);
    return 0;
}

static int cmd_set(int argc, char **argv)
{
    if (argc != 3) {
        printf("usage: set <key> <value>   (keys: sta_ssid sta_pass ap_pass "
               "meter_mac; quote values with spaces)\n");
        return 1;
    }
    const key_t_ *k = find_key(argv[1]);
    if (!k) {
        printf("unknown key '%s'\n", argv[1]);
        return 1;
    }
    const char *why = check_value(k, argv[2]);
    if (why) {
        printf("%s: %s\n", k->key, why);
        return 1;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_str(h, k->key, argv[2]);
        if (err == ESP_OK)
            err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) {
        printf("could not save: %s\n", esp_err_to_name(err));
        return 1;
    }
    printf("saved %s; type 'restart' to use it\n", k->key);
    return 0;
}

static int cmd_unset(int argc, char **argv)
{
    if (argc != 2 || !find_key(argv[1])) {
        printf("usage: unset <key>   (back to the built-in default)\n");
        return 1;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_erase_key(h, argv[1]);
        if (err == ESP_ERR_NVS_NOT_FOUND)
            err = ESP_OK;
        if (err == ESP_OK)
            err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) {
        printf("could not erase: %s\n", esp_err_to_name(err));
        return 1;
    }
    printf("%s back to default; type 'restart' to use it\n", argv[1]);
    return 0;
}

static int cmd_restart(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    esp_restart();
    return 0;
}

void settings_console_start(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t rc = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    rc.prompt = "dmm>";
    esp_err_t err = ESP_FAIL;

#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    esp_console_dev_usb_serial_jtag_config_t hw =
        ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    err = esp_console_new_repl_usb_serial_jtag(&hw, &rc, &repl);
#elif defined(CONFIG_ESP_CONSOLE_UART_DEFAULT) || defined(CONFIG_ESP_CONSOLE_UART_CUSTOM)
    esp_console_dev_uart_config_t hw = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    err = esp_console_new_repl_uart(&hw, &rc, &repl);
#endif
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "no serial console: %s", esp_err_to_name(err));
        return;
    }

    esp_console_register_help_command();
    const esp_console_cmd_t cmds[] = {
        {.command = "config", .help = "Show the settings", .func = &cmd_config},
        {.command = "set",
         .help = "set <key> <value>: save a setting (sta_ssid, sta_pass, "
                 "ap_pass, meter_mac)",
         .func = &cmd_set},
        {.command = "unset",
         .help = "unset <key>: back to the built-in default",
         .func = &cmd_unset},
        {.command = "restart", .help = "Restart the bridge", .func = &cmd_restart},
    };
    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++)
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmds[i]));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
