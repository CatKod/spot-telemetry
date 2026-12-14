idf_component_register(
    SRCS
        "main.c"
        "app_gateway.c"
        "port_uart.c"
        "port_link_h7.c"
        "port_link_cam.c"
        "port_link_p4.c"
        "port_mqtt.c"
        "port_cloud.c"
        "gateway_core.c"
        "parking_core.c"
        "uart_ndjson.c"
    INCLUDE_DIRS "."
    # IDF 5.5 splits the drivers into per-peripheral components; each one that
    # provides a header we include has to be named here.
    PRIV_REQUIRES
        mqtt
        esp_http_client
        mbedtls
        esp_wifi
        esp_netif
        nvs_flash
        esp_event
        esp_driver_uart
        esp_driver_gpio
        esp_timer
        shared
)
