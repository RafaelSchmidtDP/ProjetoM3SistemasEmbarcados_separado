idf_component_register(SRCS "main.c" "dados.c" "rede.c" "interface.c" "sensores.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_i2c esp_lcd nvs_flash freertos
                                esp_timer esp_rom esp_wifi esp_netif esp_event esp_http_server
                                lwip esp_system mqtt mbedtls esp-captive-portal)