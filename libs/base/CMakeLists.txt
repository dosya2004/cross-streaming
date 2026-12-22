# spdlog is an implementation detail of log_sinks.cpp: linked privately, so no other
# target can include it (also checked by tools/check_invariants.cmake).
find_package(spdlog CONFIG REQUIRED)

ms_add_library(base
    SOURCES
        src/clock.cpp
        src/json_escape.cpp
        src/log.cpp
        src/log_sinks.cpp
        src/redact.cpp
        src/version.cpp)
target_include_directories(ms_base PRIVATE ${MS_GENERATED_INCLUDE_DIR})
target_link_libraries(ms_base PRIVATE spdlog::spdlog)

ms_add_tests(base
    SOURCES
        tests/clock_test.cpp
        tests/error_test.cpp
        tests/json_escape_test.cpp
        tests/log_sinks_test.cpp
        tests/log_test.cpp
        tests/redact_test.cpp
        tests/version_test.cpp
    DEPS ms::base)
