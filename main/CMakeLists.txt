idf_component_register(
    SRCS
        "main.c"
        "wifi_prov.c"
        "mqtt_client.c"
        "sensor.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        nvs_flash
        esp_wifi
        esp_event
        wifi_provisioning
        protocomm
        mqtt
        esp_driver_gpio
        esp_hw_support
)
