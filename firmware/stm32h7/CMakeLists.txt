cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME stm32h7)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
#
# These are user code, so they live here rather than in the CubeMX-generated
# `cmake/stm32cubemx/CMakeLists.txt` (which is overwritten on every regen).
#
# Two groups:
#   Core/Src/*.c   portable logic (parking_core, uart_ndjson) + HAL ports.
#   Core/Src/app.c the application loop that wires them together.
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/app.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/parking_core.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/uart_ndjson.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/slot_io.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/rc522.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/servo.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/tft_st7796.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/uart_link.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/lv_port_disp.c
)

#
# LVGL 9.2.2 — vendored o third_party/lvgl (xem Core/Inc/dma_buffer.h cho rang
# buoc DMA/DTCMRAM).
#
# KHONG dung CMakeLists cua LVGL: no glob toan bo src/ ke ca driver ESP32/Linux.
#
# Loc bo cac backend do hoa chi danh cho SoC co GPU va cac lib ngoai:
#   draw/vg_lite   — GPU VeriSilicon (can VGLite SDK)
#   draw/dma2d     — DMA2D cua STM32 (nhung chi D2 cua H7 co, va ta dung SW draw)
#   draw/nema_gfx  — GPU ThinkSilicon
#   draw/opengles  — OpenGL ES
#   draw/sdl       — SDL2 (desktop)
#   libs/bin_decoder — GIU LAI: day KHONG phai lib ngoai, la decoder anh loi
#                     cua LVGL va `lv_init()` goi `lv_bin_decoder_init()`.
#                     Loai no se loi link `undefined reference to
#                     lv_bin_decoder_init`.
#   libs/*          — freetype, rlottie, ffmpeg, thorvg, lodepng... (khong co
#                     tren MCU). Loai tung thu muc cu the, KHONG loai ca /libs/.
#   font/lv_font_montserrat_*.c
#                   — LOAI cac file GLYPH built-in (montserrat, simsun, unscii,
#                     source_han_sans). Giu lai `lv_font.c`,
#                     `lv_font_fmt_txt.c`, `lv_binfont_loader.c` vi do la loi
#                     engine font, thieu chung se loi link.
#                     Font built-in duoc compile voi `-r 0x20-0x7F` (ASCII
#                     only) nen KHONG hien duoc "Cổng", "CHỖ TRỐNG",
#                     "Quét thẻ" — no ve o vuong hoac bo qua ky tu.
#                     Thay bang font tu sinh co dau tieng Viet (xem ben duoi).
#
# Cac file nay van #include header cua widget ma ta da tat trong lv_conf.h, nen
# phai loai o muc CMake thi build moi qua (LVGL khong cho loai bang macro).
#
file(GLOB_RECURSE LVGL_ALL_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/lvgl/src/*.c
)
set(LVGL_SOURCES "")
set(LVGL_EXCLUDED_DIRS
    "/draw/vg_lite/"
    "/draw/dma2d/"
    "/draw/nema_gfx/"
    "/draw/opengles/"
    "/draw/sdl/"
    "/libs/barcode/"
    "/libs/ffmpeg/"
    "/libs/freetype/"
    "/libs/gif/"
    "/libs/lodepng/"
    "/libs/qrcode/"
    "/libs/rlottie/"
    "/libs/thorvg/"
    "/libs/tiny_ttf/"
    "/others/vg_lite_tvg/"
)
# Chi loai file GLYPH, giu engine font (`lv_font.c`, `lv_font_fmt_txt.c`,
# `lv_binfont_loader.c`) — thieu engine se loi link.
set(LVGL_EXCLUDED_FILES
    "/src/font/lv_font_montserrat_"
    "/src/font/lv_font_simsun_"
    "/src/font/lv_font_unscii_"
    "/src/font/lv_font_source_han_sans_"
)

foreach(lvgl_src ${LVGL_ALL_SOURCES})
    string(REPLACE "\\" "/" lvgl_src_unix "${lvgl_src}")
    set(lvgl_skip FALSE)
    foreach(lvgl_dir ${LVGL_EXCLUDED_DIRS})
        if(lvgl_src_unix MATCHES "${lvgl_dir}")
            set(lvgl_skip TRUE)
        endif()
    endforeach()
    foreach(lvgl_file ${LVGL_EXCLUDED_FILES})
        if(lvgl_src_unix MATCHES "${lvgl_file}")
            set(lvgl_skip TRUE)
        endif()
    endforeach()
    if(NOT lvgl_skip)
        list(APPEND LVGL_SOURCES ${lvgl_src})
    endif()
endforeach()

message(STATUS "LVGL: ${LVGL_ALL_SOURCES} file, dung ${LVGL_SOURCES}")

target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${LVGL_SOURCES})

#
# EEZ Studio generated UI (firmware/stm32h7/ui/src/ui).
#
# Sinh lai bang:
#   node tools/eez/gen-h7-tft-ui.js
#   "C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" \
#       --build-project firmware/stm32h7/ui/design.eez-project
#
set(EEZ_UI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ui/src/ui)
if(EXISTS ${EEZ_UI_DIR}/ui.c)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
        ${EEZ_UI_DIR}/ui.c
        ${EEZ_UI_DIR}/screens.c
        ${EEZ_UI_DIR}/styles.c
        ${EEZ_UI_DIR}/images.c
    )
    target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${EEZ_UI_DIR})
else()
    message(WARNING "EEZ UI chua duoc build: ${EEZ_UI_DIR}/ui.c khong ton tai")
endif()

#
# Font tieng Viet co dau — thay cho font built-in cua LVGL.
#
# `third_party/lvgl/src/font/` da bi loai khoi build (xem LVGL_EXCLUDED_DIRS).
# Ba file o `ui/src/fonts/` dinh nghia dung ten symbol `lv_font_montserrat_14`
# / `_16` / `_20` nen code EEZ sinh ra dung duoc khong sua gi.
#
# Sinh lai: D:\Temp\lvfontgen\gen-fonts.cmd
#   (script do nam ngoai repo vi can `lv_font_conv`; xem docstring trong do)
#
set(VI_FONT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ui/src/fonts)
if(EXISTS ${VI_FONT_DIR}/lv_font_montserrat_14.c)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE
        ${VI_FONT_DIR}/lv_font_montserrat_14.c
        ${VI_FONT_DIR}/lv_font_montserrat_16.c
        ${VI_FONT_DIR}/lv_font_montserrat_20.c
    )
else()
    message(FATAL_ERROR
        "Thieu font tieng Viet: ${VI_FONT_DIR}/lv_font_montserrat_14.c\n"
        "Chay: D:\\Temp\\lvfontgen\\gen-fonts.cmd")
endif()

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    # LVGL 9.2.2 + lv_conf.h cua H7 (firmware/stm32h7/lv_conf.h).
    # LV_CONF_INCLUDE_SIMPLE de `#include "lv_conf.h"` tim thay no.
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/lvgl
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
    #
    # Chi LV_CONF_INCLUDE_SIMPLE: `lv_conf_internal.h` se lam
    # #include "lv_conf.h" va tim thay no qua -I<firmware/stm32h7> o tren.
    #
    # KHONG dat LV_CONF_PATH="..." — CMake se bien no thanh chuoi co dau \"
    # literal, GCC doc thanh ten file co chua dau ngoac kep va bao
    #   fatal error: \"D:/.../lv_conf.h\": Invalid argument
    LV_CONF_INCLUDE_SIMPLE
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
