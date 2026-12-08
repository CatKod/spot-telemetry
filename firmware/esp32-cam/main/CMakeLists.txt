idf_component_register(
    SRCS
        "main.c"
        "app_cam.c"
        "cam_core.c"
        "cam_link.c"
        "cam_port_capture.c"
        "cam_port_ocr.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_driver_uart
        esp_driver_gpio
        esp32-camera
)
