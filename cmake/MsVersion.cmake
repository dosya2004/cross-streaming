# Version information: the project version from CMakeLists.txt plus the git commit.
# Written to a generated header included by ms_base (ms/base/version.hpp).

find_package(Git QUIET)
set(MS_GIT_SHA "unknown")
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short=12 HEAD
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE sha
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE result)
    if(result EQUAL 0 AND sha)
        set(MS_GIT_SHA "${sha}")
    endif()
endif()

set(MS_GENERATED_INCLUDE_DIR "${CMAKE_BINARY_DIR}/generated/include")
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/version_info.hpp.in"
    "${MS_GENERATED_INCLUDE_DIR}/ms/base/version_info.hpp"
    @ONLY)
