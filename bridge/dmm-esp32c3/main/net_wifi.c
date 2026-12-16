/*
 * Wi-Fi STA with fallback to a WPA2 soft-AP. See net_wifi.h.
 *
 * SPDX-License-Identifier: MIT
 */
#include "net_wifi.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "sdkconfig.h"

static const char *TAG = "wifi";

#define GOT_IP_BIT BIT0
#define FAIL_BIT BIT1
#define STA_FIRST_TRIES 5
#define STA_WAIT_MS 20000

static EventGroupHandle_t s_ev;
static volatile int s_ap_mode;
static volatile int s_had_ip;
static int s_tries;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_ap_mode)
            return;
        if (s_had_ip) {
            /* it worked before: keep trying (router reboot, out of range) */
            ESP_LOGW(TAG, "lost the network, reconnecting");
            esp_wifi_connect();
        } else if (++s_tries < STA_FIRST_TRIES) {
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_ev, FAIL_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "joined; bridge at " IPSTR ":7060", IP2STR(&e->ip_info.ip));
        s_had_ip = 1;
        s_tries = 0;
        xEventGroupSetBits(s_ev, GOT_IP_BIT);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        ESP_LOGI(TAG, "a station joined our AP");
    }
}

static void copy_field(uint8_t *dst, size_t cap, const char *src)
{
    size_t n = strlen(src);
    if (n > cap)
        n = cap;
    memset(dst, 0, cap);
    memcpy(dst, src, n);
}

static void start_ap(const bridge_settings_t *cfg)
{
    size_t plen = strlen(cfg->ap_pass);
    if (plen < 8 || plen > 63) {
        /* never run an open AP: fix it on the console */
        ESP_LOGE(TAG, "AP not started: ap_pass must be 8..63 characters "
                      "(console: set ap_pass <password>, then restart)");
        return;
    }
    wifi_config_t ac;
    memset(&ac, 0, sizeof(ac));
    copy_field(ac.ap.ssid, sizeof(ac.ap.ssid), CONFIG_DMM_AP_SSID);
    ac.ap.ssid_len = (uint8_t)strlen(CONFIG_DMM_AP_SSID);
    copy_field(ac.ap.password, sizeof(ac.ap.password), cfg->ap_pass);
    ac.ap.channel = CONFIG_DMM_AP_CHANNEL;
    ac.ap.max_connection = 4;
    ac.ap.authmode = WIFI_AUTH_WPA2_PSK;

    s_ap_mode = 1;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ac));
    ESP_ERROR_CHECK(esp_wifi_start());
    /* 192.168.4.1/24 with DHCP is esp_netif's default for the AP */
    ESP_LOGI(TAG, "AP \"%s\" up; bridge at 192.168.4.1:7060",
             CONFIG_DMM_AP_SSID);
}

void net_wifi_start(const bridge_settings_t *cfg)
{
    s_ev = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &on_event, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &on_event, NULL, NULL));

    if (cfg->sta_ssid[0]) {
        wifi_config_t sc;
        memset(&sc, 0, sizeof(sc));
        copy_field(sc.sta.ssid, sizeof(sc.sta.ssid), cfg->sta_ssid);
        copy_field(sc.sta.password, sizeof(sc.sta.password), cfg->sta_pass);
        sc.sta.threshold.authmode =
            cfg->sta_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sc));
        ESP_ERROR_CHECK(esp_wifi_start());
        ESP_LOGI(TAG, "joining \"%s\"", cfg->sta_ssid);

        EventBits_t bits = xEventGroupWaitBits(s_ev, GOT_IP_BIT | FAIL_BIT,
                                               pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(STA_WAIT_MS));
        if (bits & GOT_IP_BIT)
            return;
        ESP_LOGW(TAG, "could not join \"%s\"; starting our own AP",
                 cfg->sta_ssid);
        s_ap_mode = 1;
        ESP_ERROR_CHECK(esp_wifi_stop());
    } else {
        ESP_LOGI(TAG, "no sta_ssid set; starting our own AP");
    }
    start_ap(cfg);
}
