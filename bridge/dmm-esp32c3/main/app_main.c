/*
 * ShackBox DMM bridge for the ESP32-C3: reads a Bluetooth LE multimeter
 * and answers "R\n" on TCP port 7060 with one DMM1 line.
 *
 * NOT COMPILED OR RUN YET: written against the ESP-IDF v5 API without an
 * ESP-IDF install. See README.md.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdlib.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs_flash.h"

#include "ble_meter.h"
#include "bridge.h"
#include "net_wifi.h"
#include "settings.h"
#include "tcp_server.h"

static const char *TAG = "dmm";

static dmm_hub_t s_hub;
static SemaphoreHandle_t s_hub_mutex;

uint32_t bridge_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

dmm_hub_t *bridge_hub_lock(void)
{
    xSemaphoreTake(s_hub_mutex, portMAX_DELAY);
    return &s_hub;
}

void bridge_hub_unlock(void)
{
    xSemaphoreGive(s_hub_mutex);
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    s_hub_mutex = xSemaphoreCreateMutex();
    if (!s_hub_mutex) {
        ESP_LOGE(TAG, "no memory for the hub mutex");
        abort();
    }
    dmm_hub_init(&s_hub);

    static bridge_settings_t cfg;
    settings_load(&cfg);

    /* The console first, so a wrong Wi-Fi setting can always be fixed. */
    settings_console_start();

    net_wifi_start(&cfg);
    tcp_server_start(BRIDGE_TCP_PORT);
    ble_meter_start(&cfg);

    ESP_LOGI(TAG, "running; type 'help' on the serial console");
}
