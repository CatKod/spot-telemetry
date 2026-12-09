# UI sinh boi EEZ Studio (tools/eez/gen-p4-chatbot-ui.js).
# Code trong ../ui/src/ui/ la code sinh — KHONG sua tay, chay lai generator
# roi `EEZ Studio.exe --build-project` de sinh lai.
set(UI_DIR "${CMAKE_CURRENT_LIST_DIR}/../ui/src/ui")

idf_component_register(
    SRCS
        "mipi_dsi_lcd_example_main.c"
        "chatbot_ui.c"
        "chatbot_core.c"
        "chatbot_intent.c"
        "chatbot_parse.c"
        "chatbot_reply.c"
        "${UI_DIR}/ui.c"
        "${UI_DIR}/screens.c"
        "${UI_DIR}/styles.c"
        "${UI_DIR}/images.c"
    INCLUDE_DIRS "." "${UI_DIR}"
)
