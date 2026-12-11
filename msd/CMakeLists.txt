# msd: the headless core (ADR-0004). For now it only answers --version and --help.

add_executable(msd src/main.cpp)
target_link_libraries(msd PRIVATE ms::base ms::core ms::api)
ms_apply_options(msd)

if(MS_BUILD_TESTS)
    add_test(NAME msd.version COMMAND msd --version)
    set_tests_properties(msd.version PROPERTIES
        PASS_REGULAR_EXPRESSION "^msd [0-9]+\\.[0-9]+\\.[0-9]+ \\(([0-9a-f]+|unknown)\\)")

    add_test(NAME msd.help COMMAND msd --help)
    set_tests_properties(msd.help PROPERTIES PASS_REGULAR_EXPRESSION "Usage: msd")

    # Unknown options fail with exit code 2 (usage error).
    add_test(NAME msd.unknown_option COMMAND msd --no-such-option)
    set_tests_properties(msd.unknown_option PROPERTIES WILL_FAIL TRUE)
endif()
