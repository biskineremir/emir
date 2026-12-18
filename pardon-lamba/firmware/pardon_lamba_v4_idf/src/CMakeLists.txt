idf_component_register(
    SRCS "main.c" "donanim.c" "ayarlar.c" "ble.c" "ota_wifi.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES nvs_flash bt esp_wifi esp_netif esp_event esp_http_server app_update
                  esp_driver_rmt esp_driver_ledc esp_driver_i2c esp_driver_gpio esp_adc esp_timer lwip
)
