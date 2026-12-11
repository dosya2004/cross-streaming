# ms_api: msd's local API server. Placeholder until M2: no sources yet, but its dependency edges
# already exist and are checked (cmake/MsTargets.cmake).
ms_add_library(api DEPS base net proto core)
