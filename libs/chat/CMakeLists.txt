# ms_chat: providers, chat hub, outbound queues (ADR-0006). Placeholder until M2: no sources yet, but its dependency edges
# already exist and are checked (cmake/MsTargets.cmake).
ms_add_library(chat DEPS base net proto platform)
