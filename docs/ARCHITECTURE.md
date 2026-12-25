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
- **msb** exists from M5. It is needed because desktop apps can't keep OAuth client secrets or receive webhooks: **Kick chat arrives only through webhooks**, and Twitch refresh tokens for public clients expire after 30 days (msb acts as the confidential token broker).
- **Platform facts** (limits, costs, codecs, endpoints) are data: [PLATFORMS.md](PLATFORMS.md) + remote config (ADR-0005). Failure behavior is specified in [SCENARIOS.md](SCENARIOS.md).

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
- Ingest is behind `IIngest`. v1: libav RTMP listener on localhost. libav's listener accepts one client and exits when it disconnects, so the ingest **re-arms in a loop** and the outputs wait out a grace period (MED-01). Cloud: SRT (passphrase + stream ID) and our own RTMP ingest (ADR before v2). Ingest input is fuzzed.
- Outputs speak RTMP and **RTMPS** (Kick requires TLS), so FFmpeg is built with OpenSSL.
- Timestamps are 64-bit internally and rebased per output, so multi-day streams never wrap (MED-13).
- **Preflight (intersection rule):** one passthrough stream must satisfy every selected platform at once. Codec, bitrate cap, keyframe interval and rate control are checked against the intersection from PLATFORMS.md. If they don't fit, Go Live is refused with the exact OBS settings to change. With Kick or Twitch selected, that means H.264, CBR, 2 s keyframes, ≤ 8 Mbps. v1 officially supports single-track H.264/AAC.
- **Uplink check:** when every output falls behind at once, the cause is the streamer's upload, not a platform (MED-07). The UI says so and suggests a lower bitrate, fewer platforms or the cloud relay.
- Later: an optional per-output transform stage (transcoding, vertical crop) between ingest and output. It must keep **Twitch quality ≥ every other output** (Twitch simulcast guidelines).

## Chat

- `IChatProvider`: `connect`, `send`, `moderate`, `caps()`. Each adapter only translates platform payloads to and from `ChatEvent`.
- `ChatEvent` carries content as **fragments** (text / emote / mention / link), normalized roles, and event types (message, paid, sub, follow, raid, deleted, banned).
- The merged timeline is ordered by receive time.
- Outbound messages go through a token-bucket rate limiter per provider. Our own echoes are suppressed by `platform_msg_id`.
- Viewer messages are **not** copied into other platforms' chats by default (spam, ToS, loops). The overlay is the cross-platform view.
- Moderation: one rules engine; actions are mapped to each platform by `caps()`; manual identity links; audit log.

| Platform | Read | Write |
|---|---|---|
| Twitch | EventSub WebSocket (`channel.chat.message`); no replay after a disconnect → gap marker | Helix Send Chat Message (`user:write:chat`) |
| YouTube | **`liveChatMessages.streamList`** (push, 5 units per connection), resumable with a page token | Data API |
| Kick | **Webhooks only**, received by msb and relayed to msd; at least once, deduplicated | Public API |

Delivery semantics: ADR-0006 (dedup, gap markers, per-platform send results, flood control).

**YouTube quota is per Google Cloud project, shared by all users.** It is a global budget: clients report usage (connections, sends), msb adjusts limits through remote config, and an alert fires at 70%. **Kick caps unverified apps at 1,000 chat subscriptions**: alert at 70%, and apply for verification before the beta.

## Session orchestrator

`Idle → Preparing → Live → Ending → Idle`. Preparing refreshes tokens, fetches stream keys from the platform APIs, sets title and category everywhere, binds the YouTube broadcast and its `liveChatId`, and runs preflight.

While Live, the orchestrator handles **per-platform rollover**: when one platform ends its broadcast on its side (maximum length, YouTube marks it completed), only that platform gets a new broadcast, stream key and chat binding (MED-14, CHT-13). Rotated stream keys are refetched (MED-16).

If the UI closes or crashes, msd keeps the session live and the reopened UI reattaches (APP-02).

## Concurrency and errors

- Components are actors on Asio strands with no shared mutable state. Media threads talk to them only through bounded queues.
- Each provider and output has a supervisor: restart with backoff, then mark it "degraded". A failure never takes down the parts next to it.
- `std::expected<T, Error>` at module boundaries, with error codes like `youtube.quota_exceeded`.
- Time and network are injected (`Clock`, `HttpClient`, `WsClient`), so tests can simulate long streams in seconds.

## Compliance

- **Merged-chat overlay:** Twitch's written simulcast guidelines prohibited merged chat in the Twitch broadcast; reports say enforcement was relaxed in 2026. The overlay is a **per-session opt-in** with a warning when Twitch is an output, and its default for Twitch sessions can be changed through remote config (BIZ-03).
- **Twitch quality ≥ other platforms:** automatically true with passthrough; enforced by the transform stage later.
- **Data retention:** chat history is purged per platform; YouTube data at most 30 days (BIZ-05). User deletion requests are completed within 30 days (BIZ-06).

## Local API security

Binds to 127.0.0.1 only, with a random per-install token, `Origin`/`Host` checks against DNS rebinding, a separate read-only overlay token, OAuth tokens kept in the OS keychain, and a versioned protocol with capability negotiation (N-1 supported).

## Observability

JSON-line logs (`ms::log`): stable dotted event names, correlation fields bound with `Logger::with()`, timestamps from the injected `Clock`, an async writer that drops the oldest line rather than block. Redaction in three layers: `Secret`/`Personal` types, registered secret values, and URL/parameter/JSON/bearer patterns for text we don't control. An "Export diagnostics" bundle. A session recorder feeding `ms-replay`. Sentry crash reports, with symbols uploaded by CI. Opt-in aggregate telemetry: never chat content or usernames.

## Backend (msb)

- One binary with roles (`--roles=api,webhooks,scheduler`), running behind Caddy, which handles TLS, HTTP/2 and limits.
- Small in-house router on Beast. Postgres through libpqxx on a thread pool. Forward-only `.sql` migrations via `msb migrate`.
- Login only with Twitch or Google (no passwords). Opaque session tokens stored hashed.
- Remote config is signed with Ed25519 (libsodium); clients trust a keyring (current + next key), validate the schema, and keep the last-known-good copy (BE-02..04).
- Token broker: msb is the confidential OAuth client, so brokered Twitch tokens don't expire after 30 days. Tokens are refreshed at 80% of their lifetime, so short msb outages don't matter (BE-01).
- Billing goes through a merchant of record (Paddle / Lemon Squeezy).
- Hardening: Caddy in front, nightly fuzzing, ASan/UBSan, hardened compiler flags and libstdc++ hardening mode, distroless non-root read-only container with seccomp.

## Infrastructure

- Hetzner + Cloudflare DNS, managed with OpenTofu in `infra/`. Docker Compose; no Kubernetes until needed.
- Postgres with nightly backups and an automated monthly restore test.
- Webhook receivers: 2 instances. If Kick deliveries fail for more than a day, Kick unsubscribes us, so a health check verifies the subscriptions and re-subscribes automatically (CHT-14).
- Prometheus + Grafana. Every alert links to a runbook. Alerts go to the owner on Telegram and open a GitHub issue.
- Cloud relay nodes are drained, never restarted, during deploys. **A deploy never cuts a live stream.**

## Release safety

CI on macOS, Windows and Linux with ASan, UBSan and TSan. Staged rollout (internal → beta → 10% → 100%) that halts automatically if crash-free sessions drop. Never update mid-stream. SQLite migrations are tested from every past release.
