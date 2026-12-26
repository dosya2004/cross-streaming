# Maintainer guide

This file is the entry point for anyone maintaining this repo, human or agent. Agents keep no memory between sessions: **whatever is not written down here or in `docs/` does not exist.** Update this file when the structure or a rule changes.

## Project in one paragraph

One OBS ingest is relayed without re-encoding to Twitch, YouTube and Kick, and their chats are merged into one unified chat (read, reply everywhere, moderate across platforms, overlay). Desktop app first; a paid cloud relay later runs the same core on servers. **All our code is C++23** (ADR-0001). See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Status

M0 in progress: build system, CI, `ms_base` (errors, clock, version, JSON-line logging with redaction) and `msd --version`. The other libraries are placeholders that already enforce their dependency edges. See [docs/ROADMAP.md](docs/ROADMAP.md).

## Build and test

Needs CMake ≥ 3.28, Ninja, pkg-config, a C++23 compiler (GCC 14, Clang 19+, Apple Clang 17+, MSVC 19.5x / VS 2026, as in CI) and vcpkg checked out at the `builtin-baseline` in `vcpkg.json`, with `VCPKG_ROOT` set. pkg-config is easy to miss: CI images have it, a fresh Mac doesn't, and vcpkg's gtest port fails without it (macOS: `brew install ninja pkgconf`).

```
git clone https://github.com/microsoft/vcpkg ~/vcpkg
git -C ~/vcpkg checkout <builtin-baseline from vcpkg.json>
~/vcpkg/bootstrap-vcpkg.sh -disableMetrics
export VCPKG_ROOT=~/vcpkg
```

```
cmake --preset debug          # also: release, asan, tsan
cmake --build --preset debug
ctest --preset debug
cmake -P tools/check_invariants.cmake      # invariants only, no build needed
clang-format -i $(git ls-files '*.cpp' '*.hpp')   # clang-format 23, as in CI
```

CI ([.github/workflows/ci.yml](.github/workflows/ci.yml)) runs the invariants, formatting, builds on Linux (GCC debug and release, ASan+UBSan, Clang TSan), macOS and Windows, and clang-tidy. The `ci-*` presets add warnings-as-errors.

CI runner images are pinned (`ubuntu-24.04`, `macos-26`, `windows-2025`), never `-latest`: a label migration silently changes the compiler. Moving to a new image is a PR of its own. GitHub's macOS arm64 runners sometimes can't be acquired; [retry-unstarted.yml](.github/workflows/retry-unstarted.yml) re-runs a run (up to 3 attempts in all) when its only failures are jobs that never started. A job that ran and failed is never retried (MNT-02). To tell the two apart by hand, a job that never started has no steps, and its annotation says "The job was not acquired by Runner".

## Code layout

- `libs/<name>/` → target `ms_<name>` (alias `ms::<name>`): `include/ms/<name>/` public headers, `src/`, `tests/`. Created with `ms_add_library()` in [cmake/MsTargets.cmake](cmake/MsTargets.cmake), which **rejects dependencies the architecture doesn't allow** and any Qt dependency.
- `msd/`: the headless core executable.
- `tools/check_invariants.cmake`: text checks for invariants 1, 2, 6, 11 and doc references. A line can opt out with `// invariant-ok: <reason>`.
- `tests/quarantine.txt`: flaky tests taken out of the blocking CI run, each with an issue; `tools/quarantine.cmake` fails CI when an entry is older than 14 days (MNT-02). Never add retries instead.
- `.github/dependabot.yml`: weekly PRs moving the vcpkg baseline and GitHub Actions. Review the port changes in the PR; hold a port back with a vcpkg `overrides` entry and a reason.
- Naming (enforced by clang-tidy): `CamelCase` types, `snake_case` functions and variables, `trailing_` private members, `kCamelCase` constants. Errors and log events use dotted codes like `ingest.port_in_use`.

## Ownership and approvals

- **Owner (human):** platform developer accounts, Google verification, secrets and signing keys, legal, payments, domain. **Approves every merge to `main`**, every release and every production deploy.
- **Maintainer (agent):** code, tests, CI, infra-as-code, triage, dependency updates, runbooks, incident diagnosis. Works on branches and opens PRs. **Never merges or deploys without the owner's approval.**
- **Alerts:** go to the owner on Telegram and are also opened as GitHub issues.

## Invariants (enforced by CI once M0 lands)

1. No Qt outside `app/`. The `ms_*` libraries must build on a server with no Qt installed.
2. No `std::chrono::*::now()` outside the `Clock` implementation. Inject `Clock`.
3. No direct sockets or HTTP in logic. Go through `ms_net` `HttpClient` / `WsClient` interfaces. **Exception:** media I/O done by libav inside `ms_media`, behind `IIngest` / `IOutput`, tested with the local rig.
4. No blocking calls on an Asio strand. Database and blocking work go to their dedicated pools.
5. `std::expected<T, Error>` at module boundaries; exceptions never cross a module.
6. No raw `new`/`delete`, no C string functions on external input.
7. Every platform payload parse path has a fixture in `fixtures/<platform>/`.
8. Every bug fix comes with a regression test.
9. Every alert has a runbook in `docs/runbooks/`.
10. Chat text is never rendered as HTML (overlay: `textContent` only).
11. Log only through `ms::log` (it redacts; see `libs/base/include/ms/base/log.hpp`). Pass tokens and stream keys as `log::Secret`, chat text and usernames as `log::Personal`, and register loaded keys with the `Redactor`. None of them may reach logs, at any level, or telemetry.
12. No platform limit, cost, codec rule or endpoint hardcoded in logic: read it from remote config, whose defaults come from `docs/PLATFORMS.md` (ADR-0005).
13. Every scenario in `docs/SCENARIOS.md` has a test, or an open issue saying it doesn't.
14. Chat, UI, backend and telemetry failures must never interrupt the outgoing video.

## Where things are

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): components and how they fit
- [docs/PLATFORMS.md](docs/PLATFORMS.md): every platform fact, with source and confidence. **Check it before touching an adapter.**
- [docs/SCENARIOS.md](docs/SCENARIOS.md): failure scenarios, promised behavior, tests
- [docs/ROADMAP.md](docs/ROADMAP.md): milestones and checkpoints
- [docs/adr/](docs/adr/): decisions

## Decisions

Every significant decision is an ADR in [docs/adr/](docs/adr/). Before changing something an ADR covers, write a new ADR that supersedes it.
