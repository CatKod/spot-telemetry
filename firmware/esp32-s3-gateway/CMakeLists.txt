cmake_minimum_required(VERSION 3.16)

# `firmware/shared` giu logic Wi-Fi dung chung (wifi_select + wifi_mgr) cho ca
# hai firmware ESP32. Dat ngoai project de khong copy 2 ban.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../shared")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32-s3-gateway)
