# The firmware for the reference board. Use tools/build.sh dev|release; it picks the settings below.
cmake_minimum_required(VERSION 3.22)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/firmware")
set(COMPONENTS firmware)                  # and what it needs, not all of ESP-IDF
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" PROJECT_VER LIMIT_COUNT 1)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(recorder)
