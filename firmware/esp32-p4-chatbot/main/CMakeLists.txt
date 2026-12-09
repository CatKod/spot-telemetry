# Panel JD9365 10.1" (800x1280) — driver vendor tai `components/esp_lcd_jd9365_10_1`.
#
# Them `fatfs` + `sdmmc` cho the MicroSD (kho chua trong so model LLM).
# LVGL 9.2.2 giu nguyen: ban da kiem chung chay tren board nay.

idf_component_register(
    SRCS
        "main.c"
        "app_p4.c"
        "chatbot_core.c"
        "chatbot_intent.c"
        "chatbot_reply.c"
        "chatbot_parse.c"
        "chatbot_link.c"
        "chatbot_console.c"
        "port_display.c"
        "port_sd.c"
        "ui_p4.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        nvs_flash
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_driver_i2c
        esp_driver_gpio
        esp_driver_sdmmc
        esp_timer
        esp_lcd
        esp_hw_support
        esp_mm
        fatfs
        sdmmc
        esp_lcd_jd9365_10_1
)

# LVGL: component tu registry, khai bao o day de duong phu thuoc ro rang.
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_link_libraries(${COMPONENT_LIB} PRIVATE ${lvgl_lib})
