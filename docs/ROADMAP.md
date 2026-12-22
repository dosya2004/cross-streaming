# Roadmap

Sizes are for one full-time developer: S ≈ 1–2 days, M ≈ 3–5 days, L ≈ 1–2 weeks. A milestone is done only when all its checkpoints pass. 🚦 marks a gate: stop and decide whether to continue or change direction.

Every checkpoint also includes **all scenarios tagged with that milestone** in [SCENARIOS.md](SCENARIOS.md).

Total: about 28 weeks.

```
M0 ─2w─▶ M1 ─4w─▶ M2 ─3w─▶ M3 ─3w─▶ M4 ─4w─▶ M5 ─7w─▶ M6 ─4w─▶ closed beta
         🚦C1c              🚦C3c     🚦C4c              🚦C6c
```

**Start now (critical path):** Google OAuth verification and the YouTube quota increase. They take weeks and block the beta. Apply for **Kick app verification** early too: unverified apps are capped at 1,000 chat subscriptions.

## M0 · Foundations (~2 weeks)

- [ ] 0.1 CMake presets (debug / asan / tsan / release), vcpkg manifest with a pinned baseline, C++23 — S
- [ ] 0.2 Empty targets: `ms_base`, `ms_net`, `ms_proto`, `ms_platform`, `ms_media`, `ms_chat`, `ms_core`, `ms_api`, `msd`, tests — S
- [ ] 0.3 clang-format, clang-tidy rules (invariants from CLAUDE.md), GoogleTest, spdlog — S
- [ ] 0.4 `ms_base`: `Error`/`expected`, `Clock` (real + fake), JSON-line logging — M
- [ ] 0.5 `ms_net`: Beast `HttpClient` / `WsClient` interfaces + TLS implementation + fakes — L
- [ ] 0.6 GitHub Actions: macOS, Windows, Linux; ASan, TSan; a server build with no Qt — M
- [ ] 0.7 Test rig: nginx-rtmp in Docker (fake platform) + `ffmpeg` script (fake OBS) — S
- [ ] 0.8 ADR template, PR template, issue templates — S
- [x] 0.9 **Owner:** Twitch app, Google Cloud project, Kick dev account, test channels (2026-12-10) — S
- [ ] 0.10 **Owner:** submit Google OAuth verification + YouTube quota request; email Kick about verification — S
- [ ] 0.11 Dependabot + dependency advisory scan; flaky-test quarantine policy in CI (SEC-05, MNT-02) — S

**C0**
- [ ] A fresh clone builds and passes tests with one command, on all 3 OSes in CI
- [ ] `msd --version` runs
- [ ] An `ms_net` test fetches over HTTPS through the real client, and the fake client drives unit tests
- [ ] The fake-OBS script streams into the local nginx-rtmp and it plays in VLC

## M1 · Relay (~4 weeks)

- [ ] 1.1 `IIngest` + libav RTMP listener on 127.0.0.1:1935 that **re-arms** after a disconnect, rejects a second client, falls back if the port is taken; logs codec info — M
- [ ] 1.2 One output that copies packets to local nginx — M
- [ ] 1.3 Fan-out with ref-counted packets, a thread and bounded queue per output — M
- [ ] 1.4 Timestamp rebasing, cached headers, keyframe wait on reconnect — M
- [ ] 1.5 Slow-output policy (drop to keyframe), reconnect with backoff, supervisors — M
- [ ] 1.6 Handle OBS disconnecting or restarting — S
- [ ] 1.7 TOML config for outputs and keys (temporary until M4) — S
- [ ] 1.8 Per-output stats in structured logs; logger redaction of keys and tokens (SEC-03) — S
- [ ] 1.9 **RTMPS** output (FFmpeg with OpenSSL) for Kick — S
- [ ] 1.10 **Preflight** with the intersection rule from PLATFORMS.md (codec, bitrate cap, keyframes, CBR) — M
- [ ] 1.11 Uplink saturation detection (all outputs slow at once) — S

**C1a** (after 1.2)
- [ ] OBS → msd → local nginx plays in VLC

**C1b** (after 1.5)
- [ ] 3 local outputs: kill one and the other two continue without a glitch; the killed one comes back cleanly
- [ ] Throttle one output to 1 Mbps: the others are unaffected

**🚦 C1c**
- [ ] 2 hours to Twitch (`?bandwidthtest=true`), YouTube (unlisted) and Kick (RTMPS): no crash, no audio/video desync, CPU under 5%, flat memory
- [ ] Scenarios MED-01..09, MED-12 and SEC-03 pass

## M2 · Chat plumbing + Twitch (~3 weeks)

- [ ] 2.1 Typed, thread-safe event bus — M
- [ ] 2.2 `ms_proto`: `ChatEvent` + fragments + JSON, with tests — M
- [ ] 2.3 Twitch OAuth (device-code flow) + token refresh — M
- [ ] 2.4 Twitch EventSub WebSocket adapter (keepalive, server-requested reconnect) + fixtures — M
- [ ] 2.5 Twitch emotes parsed into fragments — S
- [ ] 2.6 `ms_api` on the `ms_net` server: token auth, Origin/Host checks, protocol v1 — M
- [ ] 2.7 Overlay (vanilla JS, `textContent` only, strict CSP) with a read-only token — M
- [ ] 2.8 Session recorder + `ms-replay`; first fuzz targets — M

**C2a**
- [ ] Twitch chat arrives as normalized JSON; fixtures and replay tests pass

**C2b**
- [ ] The overlay shows Twitch chat in OBS with under 1 second of delay

**C2c** (security)
- [ ] A foreign `Origin` is rejected; the overlay token can't call control methods; the API port isn't reachable from the LAN; malicious chat payloads render as text

## M3 · YouTube + two-way chat (~3 weeks)

- [ ] 3.1 Google OAuth (loopback + PKCE) — M
- [ ] 3.2 Find the active broadcast → `liveChatId` — M
- [ ] 3.3 YouTube chat reader on **`streamList`** (resume with page token) + quota tracker counting connections — L
- [ ] 3.4 `send()`: Twitch Helix + YouTube insert — M
- [ ] 3.5 Per-provider token-bucket limiters + outbound queue — M
- [ ] 3.6 Echo suppression; merged timeline ordering — S
- [ ] 3.7 Minimal web control page for sending (temporary) — S
- [ ] 3.8 `ms-canary` for Twitch and YouTube, scheduled daily in CI — M

**C3a**
- [ ] Twitch and YouTube chat merged in one overlay

**C3b**
- [ ] One reply appears on both platforms and is shown once in the unified chat

**🚦 C3c**
- [ ] 4-hour stream: quota stays within budget and **0 messages are lost** compared with each platform's own chat
- [ ] Shown to 3–5 real streamers; their feedback sets the priorities for M5

## M4 · Desktop app + Go Live (~4 weeks)

- [ ] 4.1 Qt app shell: starts and supervises msd, connects to the API — M
- [ ] 4.2 Account connection screens (OAuth from the UI) — M
- [ ] 4.3 Tokens moved to the OS keychain — S
- [ ] 4.4 SQLite: settings, chat history, migrations + upgrade tests — M
- [ ] 4.5 Stream keys fetched via the platform APIs (the TOML keys are removed) — M
- [ ] 4.6 Go Live state machine + title and category sync across platforms — L
- [ ] 4.7 Chat panel: unified view, reply box, choice of platforms — L
- [ ] 4.8 Health panel; diagnostics export — M
- [ ] 4.9 Per-platform **rollover** (new broadcast / key / chat binding) and key refetch (MED-14..16, CHT-13) — M
- [ ] 4.10 Overlay as a per-session opt-in with the Twitch warning (BIZ-03); chat history retention per platform (BIZ-05) — S

**C4a**
- [ ] A new user installs, connects Twitch and YouTube, and goes live without touching config files or stream keys

**C4b**
- [ ] Kill msd mid-stream: the app restarts it and the streams recover within 10 seconds

**🚦 C4c**
- [ ] A non-technical person sets it up and goes live without help

## M5 · Backend + Kick + moderation (~7 weeks)

- [ ] 5.1 `msb` skeleton: router, middleware, roles, Caddy, hardened flags, distroless image — L
- [ ] 5.2 `ms_db`: libpqxx pool + `msb migrate`; Postgres integration tests in CI — M
- [ ] 5.3 Login with Twitch/Google, sessions, **confidential OAuth token broker** (ends the 30-day Twitch re-login) — L
- [ ] 5.4 Signed remote config with kill switches + quota budget control — M
- [ ] 5.5 Webhook receiver (2 instances, idempotent, RSA signature check) + relay to msd + subscription health check that re-subscribes (CHT-14) — M
- [ ] 5.6 Kick adapter (chat via msb, send, moderation) + Kick output — L
- [ ] 5.7 Moderation actions per provider; rules engine; audit log; identity links — L
- [ ] 5.8 Paid events normalized and shown in the overlay — M
- [ ] 5.9 Infra: OpenTofu, backups + monthly restore test, Prometheus/Grafana, Telegram alerts, runbooks — L
- [ ] 5.10 Nightly fuzzing of every internet-facing parser — S

**C5a**
- [ ] Kick chat appears in the unified chat; restarting msb loses no messages

**C5b**
- [ ] A blocked word on any platform is deleted on that platform within 2 seconds and logged

**C5c**
- [ ] "Ban everywhere" on a linked identity bans the user on all 3 platforms

**C5d**
- [ ] An automated restore from backup passes; a test alert reaches Telegram and opens an issue

## M6 · Closed beta (~4 weeks)

- [ ] 6.1 Installers: Windows (signed) and macOS (notarized) — M
- [ ] 6.2 Auto-update with staged rollout and automatic halt — M
- [ ] 6.3 Sentry + symbol upload from CI — S
- [ ] 6.4 Nightly soak test (8 hours on the fake clock) + a real 30-minute relay test — M
- [ ] 6.5 Merchant-of-record billing integration — M
- [ ] 6.6 Privacy policy and terms; landing page; feedback channel — S
- [ ] 6.7 Bring 20–50 beta streamers on board — M

**C6a**
- [ ] Clean Windows and macOS installs with no OS security warnings

**C6b**
- [ ] 8-hour soak test: no crash, flat memory

**🚦 C6c**
- [ ] 20+ streamers × 3+ streams each, at least 99% of sessions crash-free
- [ ] Measure how many hit upload-bandwidth limits. That decides whether to build the cloud relay (v2)
