# Warnings, hardening and sanitizers for every target of ours.
# Applied through ms_apply_options(); third-party code is not affected.

function(ms_apply_options target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
        if(MS_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
            -Wconversion -Wsign-conversion -Wshadow
            -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual
            -Wnull-dereference -Wimplicit-fallthrough)
        if(MS_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()

        # Hardening (ARCHITECTURE.md, backend section): applies to every build of ours.
        target_compile_options(${target} PRIVATE -fstack-protector-strong)
        if(NOT APPLE)
            target_compile_options(${target} PRIVATE -fstack-clash-protection)
        endif()
        # Bounds-checked standard library: libstdc++ assertions / libc++ hardening.
        target_compile_definitions(${target} PRIVATE
            _GLIBCXX_ASSERTIONS
            _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST)
        # _FORTIFY_SOURCE needs optimization and must not be combined with ASan.
        if(NOT MS_SANITIZE)
            target_compile_options(${target} PRIVATE
                $<$<NOT:$<CONFIG:Debug>>:-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3>)
        endif()
    endif()

    # Apple's linker warns when a static library reaches a target by two paths
    # (directly and through another library). That is expected with our layering.
    if(APPLE)
        target_link_options(${target} PRIVATE LINKER:-no_warn_duplicate_libraries)
    endif()

    if(MS_SANITIZE)
        if(MSVC)
            message(FATAL_ERROR "MS_SANITIZE is only supported with GCC and Clang")
        endif()
        list(JOIN MS_SANITIZE "," sanitizers)
        target_compile_options(${target} PRIVATE
            -fsanitize=${sanitizers} -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(${target} PRIVATE -fsanitize=${sanitizers})
    endif()
endfunction()
