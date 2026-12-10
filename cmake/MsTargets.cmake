# Helpers that create our targets and enforce the architecture's dependency rules.
#
# The allowed dependencies between our libraries are the ones in docs/ARCHITECTURE.md.
# A library may only depend on libraries listed for it here; a new edge needs an
# ARCHITECTURE.md change in the same PR.

set(MS_ALLOWED_DEPS_base     "")
set(MS_ALLOWED_DEPS_net      "base")
set(MS_ALLOWED_DEPS_proto    "base")
set(MS_ALLOWED_DEPS_platform "base;net;proto")
set(MS_ALLOWED_DEPS_media    "base")
set(MS_ALLOWED_DEPS_chat     "base;net;proto;platform")
set(MS_ALLOWED_DEPS_core     "base;net;proto;platform;media;chat")
set(MS_ALLOWED_DEPS_api      "base;net;proto;core")

# ms_add_library(<name> [SOURCES ...] [DEPS ...] [EXTERNAL ...])
#   Creates target ms_<name> (alias ms::<name>) from libs/<name>.
#   With no SOURCES it is an INTERFACE library: a placeholder that already carries
#   its dependency edges, so the graph is enforced before the code exists.
#   DEPS are our libraries (short names); EXTERNAL are third-party targets.
function(ms_add_library name)
    cmake_parse_arguments(ARG "" "" "SOURCES;DEPS;EXTERNAL" ${ARGN})

    if(NOT DEFINED MS_ALLOWED_DEPS_${name})
        message(FATAL_ERROR "ms_${name}: unknown library; add it to cmake/MsTargets.cmake")
    endif()
    foreach(dep IN LISTS ARG_DEPS)
        if(NOT dep IN_LIST MS_ALLOWED_DEPS_${name})
            message(FATAL_ERROR
                "ms_${name} may not depend on ms_${dep} (allowed: ${MS_ALLOWED_DEPS_${name}}). "
                "See docs/ARCHITECTURE.md.")
        endif()
    endforeach()
    # Invariant 1: no Qt outside app/.
    foreach(ext IN LISTS ARG_EXTERNAL)
        if(ext MATCHES "^Qt")
            message(FATAL_ERROR "ms_${name} may not link ${ext}: no Qt outside app/ (CLAUDE.md)")
        endif()
    endforeach()

    list(TRANSFORM ARG_DEPS PREPEND "ms::" OUTPUT_VARIABLE dep_targets)

    if(ARG_SOURCES)
        add_library(ms_${name} STATIC ${ARG_SOURCES})
        target_include_directories(ms_${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
        target_link_libraries(ms_${name} PUBLIC ${dep_targets} ${ARG_EXTERNAL})
        ms_apply_options(ms_${name})
    else()
        add_library(ms_${name} INTERFACE)
        target_link_libraries(ms_${name} INTERFACE ${dep_targets} ${ARG_EXTERNAL})
    endif()
    add_library(ms::${name} ALIAS ms_${name})
endfunction()

# ms_add_tests(<name> SOURCES ... [DEPS ...])
#   Creates the GoogleTest executable ms_<name>_tests and registers its tests.
function(ms_add_tests name)
    if(NOT MS_BUILD_TESTS)
        return()
    endif()
    cmake_parse_arguments(ARG "" "" "SOURCES;DEPS" ${ARGN})
    add_executable(ms_${name}_tests ${ARG_SOURCES})
    target_link_libraries(ms_${name}_tests PRIVATE ${ARG_DEPS} GTest::gtest_main)
    ms_apply_options(ms_${name}_tests)
    gtest_discover_tests(ms_${name}_tests DISCOVERY_MODE PRE_TEST)
endfunction()
