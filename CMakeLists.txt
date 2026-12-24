# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)

set(PROJECT_VER "1.17.0")   # TamaNest version (shown in SETTINGS > UPDATE; updates compare it)
# Test builds without editing this file: idf.py -B build-dev -DTAMANEST_VER=0.9.9 ... (see docs/RELEASE.md)
if(DEFINED TAMANEST_VER)
    set(PROJECT_VER "${TAMANEST_VER}")
endif()
# Board: the AMOLED 2.16 by default; the 1.54-inch LCD board with
#   idf.py -B build-lcd154 -DTAMANEST_BOARD=lcd154 -DSDKCONFIG=sdkconfig.lcd154 build
# (its own sdkconfig, made from sdkconfig.defaults + bsp/sdkconfig.defaults.lcd154; binary tamanest_lcd154.bin)
if(TAMANEST_BOARD STREQUAL "lcd154")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;bsp/sdkconfig.defaults.lcd154")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

add_compile_options(-Wno-format)
if(TAMANEST_BOARD STREQUAL "lcd154")
    project(tamanest_lcd154)   # (a different project name: updates for one board are refused by the other)
else()
    project(tamanest)
endif()

# (2026-12-16) Internal RAM guard: the build fails when the firmware's fixed internal RAM grows by more than
# 1 KB over the recorded baseline for this build folder (tools/ram_budget.json). See tools/ramcheck.py.
# (A developer tool: skipped when tools/ramcheck.py is not there, as in the public source.)
if(EXISTS "${CMAKE_SOURCE_DIR}/tools/ramcheck.py")
    idf_build_get_property(_tn_python PYTHON)
    get_filename_component(_tn_key "${CMAKE_BINARY_DIR}" NAME)
    string(REGEX REPLACE "gcc(\\.exe)?$" "" _tn_prefix "${CMAKE_C_COMPILER}")
    add_custom_command(TARGET ${CMAKE_PROJECT_NAME}.elf POST_BUILD
        COMMAND ${_tn_python} ${CMAKE_SOURCE_DIR}/tools/ramcheck.py $<TARGET_FILE:${CMAKE_PROJECT_NAME}.elf> ${_tn_key} --prefix=${_tn_prefix}
        VERBATIM)
endif()
