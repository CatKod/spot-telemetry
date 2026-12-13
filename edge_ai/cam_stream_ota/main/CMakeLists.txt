idf_component_register(
    SRCS "main.c" "wifi_mgr.c" "cam_web.c"
    INCLUDE_DIRS "."
    REQUIRES esp_http_server esp_wifi esp_netif esp_event nvs_flash app_update esp_timer driver
)
