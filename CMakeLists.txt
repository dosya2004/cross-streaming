cmake_minimum_required(VERSION 3.28)

# Our own vcpkg triplets (cmake/triplets). On Windows: static libraries, dynamic CRT,
# wide file names for spdlog.
set(VCPKG_OVERLAY_TRIPLETS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/triplets" CACHE STRING "")
if(CMAKE_HOST_WIN32 AND NOT DEFINED VCPKG_TARGET_TRIPLET)
    set(VCPKG_TARGET_TRIPLET "x64-windows-ms" CACHE STRING "")
endif()

project(cross_streaming
    VERSION 0.1.0
    DESCRIPTION "Multistream relay with a unified cross-platform chat"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MS_BUILD_TESTS "Build the tests" ON)
option(MS_WERROR "Treat compiler warnings as errors" OFF)
set(MS_SANITIZE "" CACHE STRING "Sanitizers: empty, 'address;undefined' or 'thread'")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(MsCompileOptions)
include(MsTargets)
include(MsVersion)

if(MS_BUILD_TESTS)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)
    include(GoogleTest)
endif()

# Libraries, in dependency order. Allowed dependencies are declared in each
# library's CMakeLists.txt and checked by ms_add_library (see cmake/MsTargets.cmake).
add_subdirectory(libs/base)
add_subdirectory(libs/net)
add_subdirectory(libs/proto)
add_subdirectory(libs/platform)
add_subdirectory(libs/media)
add_subdirectory(libs/chat)
add_subdirectory(libs/core)
add_subdirectory(libs/api)

add_subdirectory(msd)

if(MS_BUILD_TESTS)
    # Repository invariants from CLAUDE.md, also run in CI.
    add_test(NAME invariants
        COMMAND ${CMAKE_COMMAND} -DREPO_ROOT=${CMAKE_CURRENT_SOURCE_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_invariants.cmake)
    # Flaky-test quarantine policy (tests/quarantine.txt, SCENARIOS MNT-02).
    add_test(NAME quarantine
        COMMAND ${CMAKE_COMMAND} -DREPO_ROOT=${CMAKE_CURRENT_SOURCE_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/quarantine.cmake)
endif()
