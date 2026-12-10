# ADR-0001: C++23 for all our code

- **Status:** accepted
- **Date:** 2026-12-09

## Context

The product has a performance-sensitive core (media relay) and a backend that is mostly HTTP, database and OAuth glue. One agent maintains everything. The owner wants a single language.

## Decision

All our code is C++23: core, desktop app, backend and tools. The only exceptions are things that can't be C++: the overlay (vanilla HTML/CSS/JS, no build step), SQL migrations, CMake, CI YAML, Dockerfiles and OpenTofu.

## Alternatives rejected

- **Go for the backend:** less code and memory-safe, but a second language, a second toolchain, and the platform parsers would exist twice.
- **C++20:** lacks `std::expected`, which we use at every module boundary.

## Consequences

- The client and backend share `ms_base`, `ms_net`, `ms_proto` and `ms_platform`. Platform parsers and fixtures exist once.
- The internet-facing backend is written in a memory-unsafe language, so it gets defense in depth: Caddy in front, fuzzing, sanitizers, hardened flags and a locked-down container (ADR-0003).
- The backend costs about 2–3 more weeks than it would in Go.
