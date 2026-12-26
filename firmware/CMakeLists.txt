cmake_minimum_required(VERSION 3.16)

# Pure ESP-IDF C++20 build — explicitly disable Arduino component in M5Unified
set(M5UNIFIED_ARDUINO_COMPONENT OFF CACHE BOOL "Disable Arduino component in M5Unified" FORCE)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(stillpalm)
