# Architecture

## Goals

1. Stream once from OBS and go live on several platforms, without re-encoding.
2. One unified chat: read everything, reply to every platform at once, moderate across platforms, show it as an overlay.
3. Maintainable by an agent: every failure leaves a readable artifact, all infra is code, the repo is the memory.

## Components

```
                      ┌──────────────────────── msd (headless C++ core) ────────────────────┐
 OBS ──RTMP/SRT──▶    │  Media engine: ingest ──▶ per-output queue+thread ──RTMP──▶ platforms │
                      │  Chat hub ◀──▶ providers (Twitch | YouTube | Kick) ◀──▶ platform APIs │
                      │  Rules/moderation · Session orchestrator · Storage (SQLite)           │
                      │  ═══════════════════ Event bus ═══════════════════                    │
                      │  Local API (WebSocket + HTTP, 127.0.0.1, token auth)                  │
                      └──────────────┬──────────────────────────────────────────────────────┘
                         Qt app · overlay (OBS browser source) · later: remote UI

 msb (C++ backend): OAuth broker · webhook receiver · accounts · billing · signed remote config
                    · telemetry · cloud relay scheduler.  Behind Caddy (TLS).  Postgres.
```

- **msd** is headless and has no Qt. The desktop app supervises it locally; in the cloud tier the same binary runs one container per stream.
- **app** (Qt 6) and **overlay** (vanilla HTML/JS) are clients of msd's versioned API.
- **msb** exists from M5. It is needed because desktop apps can't keep OAuth client secrets or receive webhooks (Kick).

## Libraries

| Library | Contents | Used by |
|---|---|---|
| `ms_base` | `Error`/`expected`, `Clock`, logging (spdlog, JSON lines), IDs, crypto | all |
| `ms_net` | Beast HTTP/WS client and server, router, retry/backoff, rate limiter, OAuth | all |
| `ms_proto` | `ChatEvent` model, API protocol v1, remote-config schema and signature | all |
| `ms_platform` | Twitch/YouTube/Kick payload parsers and API calls (pure translation) | msd, msb, tools |
| `ms_media` | libav ingest, packet fan-out, outputs | msd |
| `ms_chat` | `IChatProvider`, chat hub, rate-limited outbound queues, echo suppression | msd |
| `ms_core` | Orchestrator, event bus, rules engine, SQLite storage, supervisors | msd |
| `ms_api` | msd's local API server | msd |
| `ms_db` | libpqxx pool on a thread pool, SQL migrator | msb |

Tools: `ms-replay` (deterministic replay of recorded sessions), `ms-canary` (live platform checks), `ms-diag`, `ms-sign-config`.

## Media engine

- Ingest reads packets. They are shared by reference (`av_packet_ref`), and each output has **its own thread and bounded queue**.
- **A slow output never stalls the others.** When its queue is full it drops to the next keyframe; if it stays behind, it reconnects with backoff.
- A reconnecting output writes its cached headers, waits for a keyframe and shifts its timestamps.
- Ingest is behind `IIngest`. v1: libav RTMP listener on localhost. Cloud: SRT (passphrase + stream ID) and our own RTMP ingest (ADR before v2). Ingest input is fuzzed.
- Before going live, the orchestrator checks the ingest codec against each platform's capabilities. v1 officially supports single-track H.264/AAC.
- Later: an optional per-output transform stage (transcoding, vertical crop) between ingest and output.

## Chat

- `IChatProvider`: `connect`, `send`, `moderate`, `caps()`. Each adapter only translates platform payloads to and from `ChatEvent`.
- `ChatEvent` carries content as **fragments** (text / emote / mention / link), normalized roles, and event types (message, paid, sub, follow, raid, deleted, banned).
- The merged timeline is ordered by receive time.
- Outbound messages go through a token-bucket rate limiter per provider. Our own echoes are suppressed by `platform_msg_id`.
- Viewer messages are **not** copied into other platforms' chats by default (spam, ToS, loops). The overlay is the cross-platform view.
- Moderation: one rules engine; actions are mapped to each platform by `caps()`; manual identity links; audit log.

| Platform | Read | Write |
|---|---|---|
| Twitch | EventSub WebSocket | Helix |
| YouTube | Polling or the streaming endpoint (pick by quota cost) | Data API |
| Kick | Webhooks via msb | Public API |

**YouTube quota is per Google Cloud project, shared by all users.** It is a global budget: clients report usage, msb adjusts polling through remote config, and an alert fires at 70%.

## Session orchestrator

`Idle → Preparing → Live → Ending → Idle`. Preparing refreshes tokens, fetches stream keys from the platform APIs, sets title and category everywhere, binds the YouTube broadcast and its `liveChatId`, and checks the codecs.

## Concurrency and errors

- Components are actors on Asio strands with no shared mutable state. Media threads talk to them only through bounded queues.
- Each provider and output has a supervisor: restart with backoff, then mark it "degraded". A failure never takes down the parts next to it.
- `std::expected<T, Error>` at module boundaries, with error codes like `youtube.quota_exceeded`.
- Time and network are injected (`Clock`, `HttpClient`, `WsClient`), so tests can simulate long streams in seconds.

## Local API security

Binds to 127.0.0.1 only, with a random per-install token, `Origin`/`Host` checks against DNS rebinding, a separate read-only overlay token, OAuth tokens kept in the OS keychain, and a versioned protocol with capability negotiation (N-1 supported).

## Observability

JSON-line logs with correlation IDs, redacted. An "Export diagnostics" bundle. A session recorder feeding `ms-replay`. Sentry crash reports, with symbols uploaded by CI. Opt-in aggregate telemetry: never chat content or usernames.

## Backend (msb)

- One binary with roles (`--roles=api,webhooks,scheduler`), running behind Caddy, which handles TLS, HTTP/2 and limits.
- Small in-house router on Beast. Postgres through libpqxx on a thread pool. Forward-only `.sql` migrations via `msb migrate`.
- Login only with Twitch or Google (no passwords). Opaque session tokens stored hashed.
- Remote config is signed with Ed25519 (libsodium).
- Billing goes through a merchant of record (Paddle / Lemon Squeezy).
- Hardening: Caddy in front, nightly fuzzing, ASan/UBSan, hardened compiler flags and libstdc++ hardening mode, distroless non-root read-only container with seccomp.

## Infrastructure

- Hetzner + Cloudflare DNS, managed with OpenTofu in `infra/`. Docker Compose; no Kubernetes until needed.
- Postgres with nightly backups and an automated monthly restore test.
- Prometheus + Grafana. Every alert links to a runbook. Alerts go to the owner on Telegram and open a GitHub issue.
- Cloud relay nodes are drained, never restarted, during deploys. **A deploy never cuts a live stream.**

## Release safety

CI on macOS, Windows and Linux with ASan, UBSan and TSan. Staged rollout (internal → beta → 10% → 100%) that halts automatically if crash-free sessions drop. Never update mid-stream. SQLite migrations are tested from every past release.
