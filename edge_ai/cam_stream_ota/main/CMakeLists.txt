idf_component_register(
    SRCS "main.c" "wifi_mgr.c" "cam_web.c" "plate_preprocess.c" "ocr_engine.cpp"
    INCLUDE_DIRS "."
    EMBED_FILES "../../models/spotlpr_v3_clean_int8.tflite"
    REQUIRES esp_http_server esp_wifi esp_netif esp_event nvs_flash app_update esp_timer driver
)
