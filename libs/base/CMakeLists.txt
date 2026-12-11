ms_add_library(base
    SOURCES
        src/clock.cpp
        src/version.cpp)
target_include_directories(ms_base PRIVATE ${MS_GENERATED_INCLUDE_DIR})

ms_add_tests(base
    SOURCES
        tests/clock_test.cpp
        tests/error_test.cpp
        tests/version_test.cpp
    DEPS ms::base)
