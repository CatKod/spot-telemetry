cmake_minimum_required(VERSION 3.16)

# `firmware/shared` giu logic Wi-Fi dung chung (wifi_select + wifi_mgr) cho ca
# hai firmware ESP32. Dat ngoai project de khong copy 2 ban.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../shared")

# Sinh `firmware/shared/*.local.h` tu `.env` TRUOC khi CMake quet include.
#
# Vi sao can buoc nay: hai header do bi `.gitignore` loai, nen tren may moi
# clone repo chung KHONG TON TAI. Khong sinh o day thi hoac build vo (thieu
# include), hoac te hon la lang le lui ve `*.example.h` — firmware nap xuong
# board chay SoftAP ma khong ai hieu vi sao.
#
# Script chi ghi file khi noi dung doi, nen build lap lai khong ton gi.
# Thieu `.env` thi no canh bao roi thoi, KHONG lam vo build: nguoi clone repo
# van phai build duoc truoc khi co cau hinh that.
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
project(esp32-s3-gateway)
