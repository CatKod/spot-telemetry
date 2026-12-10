cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# The version lives in the VERSION file, so the repository, the built image and a
# release all say the same thing. It becomes the app descriptor's version, which
# the firmware prints at boot - that is how a board found on a desk is matched to
# the build that is on it.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)

file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" NEEDLE_VERSION)
string(STRIP "${NEEDLE_VERSION}" NEEDLE_VERSION)
if(NOT NEEDLE_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
    message(FATAL_ERROR "VERSION must hold MAJOR.MINOR.PATCH, got: ${NEEDLE_VERSION}")
endif()
set(PROJECT_VER "${NEEDLE_VERSION}")
idf_build_set_property(MAJOR_VERSION "${CMAKE_MATCH_1}")
idf_build_set_property(MINOR_VERSION "${CMAKE_MATCH_2}")
idf_build_set_property(PATCH_LEVEL "${CMAKE_MATCH_3}")

project(esp32_p4_chatbot_2)
