# ms_core: orchestrator, event bus, rules, storage. Placeholder until M1: no sources yet, but its dependency edges
# already exist and are checked (cmake/MsTargets.cmake).
ms_add_library(core DEPS base net proto platform media chat)
