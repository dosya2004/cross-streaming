# Our Windows triplet: static libraries, dynamic CRT (like the community triplet
# x64-windows-static-md), so test executables need no DLLs next to them.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)

# spdlog opens log files by wide (UTF-16) name. Without this, Windows uses the ANSI code
# page and a log directory under a non-ASCII user name can't be opened. The port only
# takes this option from the triplet.
if(PORT STREQUAL "spdlog")
    set(SPDLOG_WCHAR_FILENAMES ON)
endif()
