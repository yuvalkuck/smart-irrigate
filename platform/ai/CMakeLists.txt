# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.22)

option(BUILD_UTEST "Build host unit tests only" OFF)
if(BUILD_UTEST)
    add_subdirectory(utest)
    return()
endif()

set(IDF_TARGET esp32s3 CACHE STRING "cpuType" FORCE)
IF ("${CMAKE_BUILD_TYPE}" STREQUAL "Debug")
    ADD_COMPILE_DEFINITIONS(_DEBUG)
ENDIF ("${CMAKE_BUILD_TYPE}" STREQUAL "Debug")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(irrigate-ai
        VERSION 1.0.0.0
        LANGUAGES C CXX
)
