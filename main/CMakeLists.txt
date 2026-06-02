idf_component_register(
    SRCS "main.c" "aht20.c"
    INCLUDE_DIRS "."
    REQUIRES
        driver
        esp_wifi
        esp_event
        nvs_flash
        mqtt
        json
        freertos
        esp_netif
)