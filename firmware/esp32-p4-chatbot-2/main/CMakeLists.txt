set(UI_DIR "${CMAKE_CURRENT_LIST_DIR}/../../esp32-p4-chatbot/ui/src/ui")

idf_component_register(SRCS "main.c"
                            "p4_ctx_link.c"
                            "port_link_s3.c"
                            "p4_display_ui.c"
                            "${UI_DIR}/ui.c"
                            "${UI_DIR}/screens.c"
                            "${UI_DIR}/styles.c"
                            "${UI_DIR}/images.c"
                       INCLUDE_DIRS "." "${UI_DIR}"
                       REQUIRES needle esp_psram esp_timer esp_lcd
                                esp_partition esp_hw_support esp_app_format
                       PRIV_REQUIRES esp_driver_uart esp_driver_gpio)

# Must match components/needle: bench_decode prints the per-phase counters.
# -Wshadow matches the engine component: the port declares a lot of names that
# collide with the ones around it (sessions, helpers, per-phase buffers), and a
# shadowed one is how a port bug hides in code that is otherwise warning-clean.
target_compile_options(${COMPONENT_LIB} PRIVATE -DND_PROFILE -Wshadow)
set_source_files_properties("${UI_DIR}/screens.c" "${UI_DIR}/ui.c" PROPERTIES
    COMPILE_OPTIONS "-Wno-shadow;-Wno-unused-function")
