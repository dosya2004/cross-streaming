# Maintainer guide

This file is the entry point for anyone maintaining this repo, human or agent. Agents keep no memory between sessions: **whatever is not written down here or in `docs/` does not exist.** Update this file when the structure or a rule changes.

## Project in one paragraph

One OBS ingest is relayed without re-encoding to Twitch, YouTube and Kick, and their chats are merged into one unified chat (read, reply everywhere, moderate across platforms, overlay). Desktop app first; a paid cloud relay later runs the same core on servers. **All our code is C++23** (ADR-0001). See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Status

Pre-M0: design docs only. Next: M0 scaffolding (see [docs/ROADMAP.md](docs/ROADMAP.md)).

## Ownership and approvals

- **Owner (human):** platform developer accounts, Google verification, secrets and signing keys, legal, payments, domain. **Approves every merge to `main`**, every release and every production deploy.
- **Maintainer (agent):** code, tests, CI, infra-as-code, triage, dependency updates, runbooks, incident diagnosis. Works on branches and opens PRs. **Never merges or deploys without the owner's approval.**
- **Alerts:** go to the owner on Telegram and are also opened as GitHub issues.

## Invariants (enforced by CI once M0 lands)

1. No Qt outside `app/`. The `ms_*` libraries must build on a server with no Qt installed.
2. No `std::chrono::*::now()` outside the `Clock` implementation. Inject `Clock`.
3. No direct sockets or HTTP in logic. Go through `ms_net` `HttpClient` / `WsClient` interfaces.
4. No blocking calls on an Asio strand. Database and blocking work go to their dedicated pools.
5. `std::expected<T, Error>` at module boundaries; exceptions never cross a module.
6. No raw `new`/`delete`, no C string functions on external input.
7. Every platform payload parse path has a fixture in `fixtures/<platform>/`.
8. Every bug fix comes with a regression test.
9. Every alert has a runbook in `docs/runbooks/`.
10. Chat text is never rendered as HTML (overlay: `textContent` only).
11. Never send OAuth tokens, chat content or usernames to logs at default level or to telemetry.

## Decisions

Every significant decision is an ADR in [docs/adr/](docs/adr/). Before changing something an ADR covers, write a new ADR that supersedes it.
