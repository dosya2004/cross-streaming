# Checks the repository invariants from CLAUDE.md that a text scan can catch.
# Run: cmake -DREPO_ROOT=<repo> -P tools/check_invariants.cmake
# Also registered as the CTest test "invariants" and run in CI.
#
# A line can opt out of one check with a comment naming the reason:
#     // invariant-ok: <why this line is an exception>
# Every opt-out is printed, so reviewers see them.

# Script mode starts with ancient policy defaults unless a minimum version is set.
cmake_minimum_required(VERSION 3.28)

if(NOT REPO_ROOT)
    get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
endif()

set(violations "")
set(waivers "")

function(report file line_no invariant text)
    file(RELATIVE_PATH rel "${REPO_ROOT}" "${file}")
    string(STRIP "${text}" text)
    set(violations "${violations}\n  ${rel}:${line_no}: [${invariant}] ${text}" PARENT_SCOPE)
endfunction()

# Our C++ sources: everything except third-party and build output.
file(GLOB_RECURSE sources
    "${REPO_ROOT}/libs/*.cpp" "${REPO_ROOT}/libs/*.hpp"
    "${REPO_ROOT}/msd/*.cpp" "${REPO_ROOT}/msd/*.hpp"
    "${REPO_ROOT}/backend/*.cpp" "${REPO_ROOT}/backend/*.hpp"
    "${REPO_ROOT}/tools/*.cpp" "${REPO_ROOT}/tools/*.hpp")

set(clock_impl "${REPO_ROOT}/libs/base/src/clock.cpp")
set(log_backend "${REPO_ROOT}/libs/base/src/log_sinks.cpp")

foreach(file IN LISTS sources)
    # Split into lines ourselves, keeping empty lines so line numbers stay right.
    # CMake lists treat ';' and unbalanced '[' ']' specially, so mask them while the
    # text is a list and restore them per line.
    file(READ "${file}" content)
    string(REPLACE ";" "<MS_SEMI>" content "${content}")
    string(REPLACE "[" "<MS_LSB>" content "${content}")
    string(REPLACE "]" "<MS_RSB>" content "${content}")
    string(REPLACE "\n" ";" lines "${content}")

    file(RELATIVE_PATH rel "${REPO_ROOT}" "${file}")
    set(line_no 0)
    foreach(masked IN LISTS lines)
        math(EXPR line_no "${line_no} + 1")
        string(REPLACE "<MS_SEMI>" ";" line "${masked}")
        string(REPLACE "<MS_LSB>" "[" line "${line}")
        string(REPLACE "<MS_RSB>" "]" line "${line}")

        if(line MATCHES "invariant-ok:")
            set(waivers "${waivers}\n  ${rel}:${line_no}: ${line}")
            continue()
        endif()
        # Ignore comment-only lines.
        if(line MATCHES "^[ \t]*//")
            continue()
        endif()
        # Drop trailing comments before matching.
        string(REGEX REPLACE "//.*$" "" code "${line}")

        # Invariant 1: no Qt outside app/.
        if(code MATCHES "#[ \t]*include[ \t]*[<\"](Q[A-Z][A-Za-z]*|Qt[A-Za-z]+/)")
            report("${file}" ${line_no} "1 no Qt outside app/" "${line}")
        endif()

        # Invariant 2: no direct clock reads outside the Clock implementation.
        if(NOT file STREQUAL clock_impl AND
           code MATCHES "(steady_clock|system_clock|high_resolution_clock|utc_clock|file_clock)::now[ \t]*\\(")
            report("${file}" ${line_no} "2 inject Clock" "${line}")
        endif()
        if(code MATCHES "[^A-Za-z_](time|gettimeofday|clock_gettime)[ \t]*\\([ \t]*(nullptr|NULL|0|&)")
            report("${file}" ${line_no} "2 inject Clock" "${line}")
        endif()

        # Invariant 6: no raw new/delete, no C string functions.
        if(code MATCHES "(^|[^A-Za-z0-9_])new[ \t]+[A-Za-z_:<>]+[ \t]*[\\(\\{\\[;]")
            report("${file}" ${line_no} "6 no raw new" "${line}")
        endif()
        if(code MATCHES "(^|[^A-Za-z0-9_=])delete[ \t]*(\\[\\])?[ \t]+[A-Za-z_*(]")
            report("${file}" ${line_no} "6 no raw delete" "${line}")
        endif()
        if(code MATCHES "(^|[^A-Za-z0-9_:.])(strcpy|strcat|sprintf|vsprintf|gets|strtok|strncpy|strncat)[ \t]*\\(")
            report("${file}" ${line_no} "6 no C string functions" "${line}")
        endif()

        # Invariant 11: everything logged goes through ms::log, which redacts. Only the
        # sink implementation sees spdlog; libraries never print directly. (Programs such
        # as msd may print their CLI output.)
        if(NOT file STREQUAL log_backend AND code MATCHES "#[ \t]*include[ \t]*[<\"]spdlog/")
            report("${file}" ${line_no} "11 log through ms::log" "${line}")
        endif()
        if(rel MATCHES "^(libs|backend)/" AND
           code MATCHES "(std::(cout|cerr|clog)|(^|[^A-Za-z0-9_:.])(printf|fprintf|puts|fputs|perror)[ \t]*\\()")
            report("${file}" ${line_no} "11 log through ms::log" "${line}")
        endif()
    endforeach()
endforeach()

# Docs: every scenario ID and ADR number that is referenced must exist.
file(READ "${REPO_ROOT}/docs/SCENARIOS.md" scenarios_md)
string(REGEX MATCHALL "\n\\| [A-Z][A-Z][A-Z]?-[0-9][0-9] \\|" defined_rows "${scenarios_md}")
set(defined_ids "")
foreach(row IN LISTS defined_rows)
    string(REGEX MATCH "[A-Z][A-Z][A-Z]?-[0-9][0-9]" id "${row}")
    list(APPEND defined_ids "${id}")
endforeach()

file(GLOB adr_files "${REPO_ROOT}/docs/adr/[0-9][0-9][0-9][0-9]-*.md")
set(defined_adrs "")
foreach(adr IN LISTS adr_files)
    get_filename_component(name "${adr}" NAME)
    string(SUBSTRING "${name}" 0 4 number)
    list(APPEND defined_adrs "${number}")
endforeach()

file(GLOB_RECURSE docs "${REPO_ROOT}/*.md")
list(FILTER docs EXCLUDE REGEX "/(build|vcpkg_installed)/")
set(scenario_prefixes "MED;CHT;APP;BE;BIZ;SEC;MNT")
foreach(doc IN LISTS docs)
    file(READ "${doc}" text)
    file(RELATIVE_PATH rel "${REPO_ROOT}" "${doc}")

    # Single references (MED-01) and ranges (MED-01..05).
    string(REGEX MATCHALL "[A-Z][A-Z][A-Z]?-[0-9][0-9](\\.\\.[0-9][0-9])?" refs "${text}")
    foreach(ref IN LISTS refs)
        string(REGEX MATCH "^[A-Z]+" prefix "${ref}")
        if(NOT prefix IN_LIST scenario_prefixes)
            continue()
        endif()
        string(REGEX MATCH "-([0-9][0-9])" _ "${ref}")
        set(first "${CMAKE_MATCH_1}")
        set(last "${first}")
        if(ref MATCHES "\\.\\.([0-9][0-9])$")
            set(last "${CMAKE_MATCH_1}")
        endif()
        math(EXPR first_n "1${first} - 100")
        math(EXPR last_n "1${last} - 100")
        foreach(n RANGE ${first_n} ${last_n})
            if(n LESS 10)
                set(id "${prefix}-0${n}")
            else()
                set(id "${prefix}-${n}")
            endif()
            if(NOT id IN_LIST defined_ids)
                set(violations "${violations}\n  ${rel}: [13 scenarios] ${id} is referenced but not in docs/SCENARIOS.md")
            endif()
        endforeach()
    endforeach()

    string(REGEX MATCHALL "ADR-[0-9][0-9][0-9][0-9]" adr_refs "${text}")
    foreach(ref IN LISTS adr_refs)
        string(SUBSTRING "${ref}" 4 4 number)
        if(NOT number IN_LIST defined_adrs)
            set(violations "${violations}\n  ${rel}: [docs] ${ref} is referenced but docs/adr/${number}-*.md does not exist")
        endif()
    endforeach()
endforeach()

list(LENGTH sources n_sources)
list(LENGTH defined_ids n_scenarios)
if(waivers)
    message(STATUS "Waived lines (invariant-ok):${waivers}")
endif()
if(violations)
    message(FATAL_ERROR "Invariant violations (see CLAUDE.md):${violations}")
endif()
message(STATUS "Invariants OK: ${n_sources} source files, ${n_scenarios} scenarios checked")
