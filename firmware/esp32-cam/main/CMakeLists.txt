# Model duoc nhung vao Flash rodata. Duong dan tuyet doi toi repo de khong
# phai copy file .tflite (da bi .gitignore loai) vao thu muc component.
set(SPOTLPR_MODEL "${CMAKE_CURRENT_LIST_DIR}/../../../edge_ai/models/spotlpr_v3_clean_int8.tflite")
if(NOT EXISTS "${SPOTLPR_MODEL}")
    message(FATAL_ERROR
        "Thieu model SpotLPR-V3: ${SPOTLPR_MODEL}\n"
        "Model .tflite khong commit vao git (xem .gitignore). Chay script xuat "
        "model trong edge_ai/scripts/ de tao lai truoc khi build.")
endif()

idf_component_register(
    SRCS
        "main.c"
        "app_cam.c"
        "cam_core.c"
        "cam_health.c"
        "cam_boot_stage.c"
        "cam_link.c"
        "cam_port_capture.c"
        "cam_port_ocr.c"
        "cam_plate_preprocess.c"
        "cam_ocr_engine.cpp"
        "cam_wifi.c"
        "cam_web.c"
    INCLUDE_DIRS "."
    EMBED_FILES "${SPOTLPR_MODEL}"
    PRIV_REQUIRES
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_driver_uart
        esp_driver_gpio
        esp_http_server
        esp_timer
        app_update
        esp32-camera
        esp-tflite-micro
        mdns
        shared
)
