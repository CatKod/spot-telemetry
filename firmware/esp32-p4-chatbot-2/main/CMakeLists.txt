idf_component_register(SRCS "main.c"
                            "p4_ctx_link.c"
                            "port_link_s3.c"
                       INCLUDE_DIRS "."
                       REQUIRES needle esp_psram esp_timer
                                esp_partition esp_hw_support esp_app_format
                       PRIV_REQUIRES esp_driver_uart esp_driver_gpio)

# Must match components/needle: bench_decode prints the per-phase counters.
# -Wshadow matches the engine component: the port declares a lot of names that
# collide with the ones around it (sessions, helpers, per-phase buffers), and a
# shadowed one is how a port bug hides in code that is otherwise warning-clean.
target_compile_options(${COMPONENT_LIB} PRIVATE -DND_PROFILE -Wshadow)
