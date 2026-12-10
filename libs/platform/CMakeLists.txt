# ms_platform: Twitch/YouTube/Kick translation (ADR-0005). Placeholder until M2: no sources yet, but its dependency edges
# already exist and are checked (cmake/MsTargets.cmake).
ms_add_library(platform DEPS base net proto)
