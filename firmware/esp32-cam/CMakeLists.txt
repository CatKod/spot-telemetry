cmake_minimum_required(VERSION 3.16)

# `firmware/shared` giu logic Wi-Fi dung chung (wifi_select + wifi_mgr) cho ca
# hai firmware ESP32. Dat ngoai project de khong copy 2 ban.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../shared")

# Sinh `firmware/shared/*.local.h` tu `.env` TRUOC khi CMake quet include.
# Xem giai thich day du trong CMakeLists.txt cua esp32-s3-gateway.
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    execute_process(
        COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen-firmware-secrets.mjs" --quiet
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.."
        RESULT_VARIABLE secret_gen_rc
    )
    if(NOT secret_gen_rc EQUAL 0)
        message(WARNING "gen-firmware-secrets.mjs that bai (rc=${secret_gen_rc}) — firmware se dung cau hinh mau")
    endif()
else()
    message(WARNING "khong thay node — bo qua buoc sinh firmware secret, firmware se dung cau hinh mau")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32-cam)
