cmake_minimum_required(VERSION 3.20)

if (CMAKE_HOST_APPLE AND (NOT CMAKE_SYSTEM_NAME OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        AND NOT CMAKE_TOOLCHAIN_FILE AND "$ENV{CMAKE_TOOLCHAIN_FILE}" STREQUAL ""
        AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET AND "$ENV{MACOSX_DEPLOYMENT_TARGET}" STREQUAL "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment target")
endif ()

project(tour VERSION 0.1.0 LANGUAGES NONE)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(HUXERUI_TOUR_BUILD_TESTS "Build Lib-Tour windowless tests" OFF)
include("${CMAKE_CURRENT_SOURCE_DIR}/HuxerUIProject.cmake")

huxerui_add_library(huxerui_tour
        SOURCES
            src/tour.cpp
            src/overlay.cpp
        PUBLIC_INCLUDES
            "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
            "$<INSTALL_INTERFACE:include>"
)
add_library(HuxerUI::Tour ALIAS huxerui_tour)

if (HUXERUI_LIBRARY_GRAPH_ONLY)
    return()
endif ()

target_compile_features(huxerui_tour PUBLIC cxx_std_20)

if (HUXERUI_TOUR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif ()
