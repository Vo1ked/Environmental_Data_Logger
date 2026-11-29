cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "1.1.0")

include("${CMAKE_CURRENT_LIST_DIR}/VolkCoreEmbedded/volk_core.cmake")
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(environmental_data_logger)
