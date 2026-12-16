# ShackBox DMM bridge: ESP-IDF v5 project for the ESP32-C3.
#   idf.py set-target esp32c3 && idf.py build flash monitor
# Not built yet in this repository: see README.md.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(shackbox_dmm_bridge)
