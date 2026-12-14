# Component `shared`: logic Wi-Fi dung chung cho hai firmware ESP32.
#
# `wifi_select` la thuan C (test host duoc, khong include ESP-IDF),
# `wifi_mgr` la lop ESP-IDF bao quanh no.
#
# Component nay nam NGOAI project (`firmware/shared`), duoc them vao build qua
# `EXTRA_COMPONENT_DIRS` trong CMakeLists.txt cua tung project.

idf_component_register(
    SRCS
        "wifi_select.c"
        "wifi_mgr.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        esp_wifi
        esp_netif
        esp_event
        nvs_flash
)
