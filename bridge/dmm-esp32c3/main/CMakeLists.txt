idf_component_register(SRCS "app_main.c" "settings.c" "net_wifi.c"
                            "tcp_server.c" "ble_meter.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES dmm_core bt nvs_flash esp_wifi esp_netif
                                     esp_event esp_timer console lwip)
