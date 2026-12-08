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
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        nvs_flash
        esp_driver_uart
        esp_driver_usb_serial_jtag
        esp_timer
)
