# Scenario catalog

Every scenario we have thought through, the behavior we promise, and the test that proves it. A milestone's checkpoint includes **all scenarios tagged with that milestone**. A scenario without a test is a known gap: open an issue for it.

**Rules behind every row:**
1. **The video is sacred.** Chat, UI, backend or telemetry failures must never interrupt the video going out.
2. **Isolation.** A failure in one platform affects only that platform.
3. **Degrade visibly.** Every degraded state shows in the UI with a reason, and in the logs with an error code.
4. **Recover on our own.** Retry with backoff and jitter. Ask the user only when we need them (for example, revoked access).

Test types: **U** unit test (fakes + fake clock) · **I** integration test (local rig: ffmpeg + nginx-rtmp, fake platform servers) · **F** fuzz · **C** live canary · **S** soak · **M** manual checklist

## Media

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| MED-01 | OBS disconnects for < 30 s (network blip, OBS restart) | Outputs stay connected and wait; the ingest listener re-arms; on reconnect, headers are re-sent and outputs resume at a keyframe | I | M1 |
| MED-02 | OBS gone for > grace period | Outputs close cleanly, session → Ending; platforms show "offline" | I | M1 |
| MED-03 | A second client connects to the ingest | Rejected; the first stream is unaffected | I | M1 |
| MED-04 | Port 1935 is already in use | Pick a free port, show the OBS URL to use, log `ingest.port_in_use` | I | M1 |
| MED-05 | One platform is slow (congested route) | Only that output drops to keyframes, then reconnects; the others stay at 0 drops | I (throttled nginx) | M1 |
| MED-06 | One platform refuses the connection (bad key, banned) | That output → `failed` with the reason; no retry storm (backoff capped, stops after N auth failures) | I | M1 |
| MED-07 | **Upload too small for N outputs** (bitrate × N > uplink) | Every output falls behind at once, which we detect as a correlated slowdown. Tell the user: lower the bitrate, drop a platform, or use the cloud relay | I (throttle the whole uplink) | M1 |
| MED-08 | Codec or settings not accepted by a selected platform | Preflight refuses Go Live with the exact OBS settings to change (see PLATFORMS intersection rule) | U | M1 |
| MED-09 | OBS changes resolution or encoder mid-stream (new sequence header) | Forward the new headers to every output; if a platform's rules require it, reconnect that output | I | M1 |
| MED-10 | Network change (Wi-Fi → Ethernet, VPN on/off) | All outputs reconnect; the ingest is localhost so it is unaffected | M | M4 |
| MED-11 | Laptop sleeps mid-stream | On wake, steady-clock gaps are detected and everything reconnects; nothing is computed from wall-clock time | U (fake clock) + M | M4 |
| MED-12 | Wall-clock jump (NTP, DST, manual change) | No effect: all timing uses the steady clock; wall time only for display and logs (UTC) | U | M0 |
| MED-13 | **Multi-day stream (subathon)** | Timestamps are rebased per output and never wrap (FLV timestamps are 32-bit ms); memory stays flat; logs rotate; tokens refresh | S (fake clock, 30 days) | M6 |
| MED-14 | Platform ends the broadcast on its side (max length, YouTube "completed") | Detected through the API or disconnect; the orchestrator **rolls over** that platform: new broadcast, new chat binding; the others are untouched | I (fake API) | M4 |
| MED-15 | A platform's ingest server is down or under maintenance | Reconnect to an alternative ingest endpoint from that platform's list | I | M4 |
| MED-16 | Stream key rotated by the user on the platform | Output auth fails → refetch the key through the API → reconnect; if that fails, ask the user | I | M4 |
| MED-17 | Malformed or hostile media input (cloud ingest) | The parser rejects it; the container is isolated; no crash | F | v2 |

## Chat

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| CHT-01 | Provider connection drops | Reconnect with backoff; insert a **gap marker** in the timeline ("Twitch chat: 12 s missed"), never silently lose messages; resume from a cursor where the platform allows it (YouTube page token; Kick retries webhooks) | U + I | M2 |
| CHT-02 | Duplicate delivery (Kick at-least-once, reconnect overlap) | Deduplicate by (platform, platform_msg_id) in a bounded LRU | U | M2 |
| CHT-03 | Messages out of order | Timeline ordered by receive time; per-platform order kept | U | M2 |
| CHT-04 | Token expires mid-stream | Refresh **well before** expiry (at 80% of its lifetime); a refresh during a live session never interrupts chat | U (fake clock) | M2 |
| CHT-05 | Access revoked by the user, or refresh fails permanently | Provider → `needs_login`; UI asks to reconnect; **the video continues** | U + M | M4 |
| CHT-06 | Rate limited when sending | Queue with per-platform token buckets; the UI shows "queued"/"sent"/"failed" **per platform** | U | M3 |
| CHT-07 | Sending while one platform is down | Partial success reported per platform; no blind auto-retry after N minutes (stale messages are worse than none) | U | M3 |
| CHT-08 | Own message echoes back | Suppressed by the returned platform_msg_id; fallback: author = self + text hash within 10 s | U | M3 |
| CHT-09 | **Raid or flood** (thousands of messages per minute) | Bounded queues with backpressure; the overlay samples and rate-limits rendering; the UI list is virtualized; no memory growth | S + I | M3 |
| CHT-10 | Message deleted or user banned on the platform | Remove it from the UI and overlay within 1 s | U | M3 |
| CHT-11 | Hostile content (HTML/JS, zalgo text, RTL override, 10k-char message, huge emote count) | Rendered as text only; length and fragment limits; bidi isolation; never executed | U + F | M2 |
| CHT-12 | YouTube quota runs out mid-stream | YouTube chat → `degraded: quota`; other platforms unaffected; global budget alert | U | M3 |
| CHT-13 | YouTube broadcast changes (rollover, new scheduled event) | Re-resolve `liveChatId`, rebind the stream; insert a gap marker | I | M3 |
| CHT-14 | Kick webhook delivery is down (msb outage) | msb has 2 instances; Kick retries; if down > 1 day Kick **unsubscribes**, so a health check re-subscribes automatically and alerts | I + C | M5 |
| CHT-15 | Our app hits the Kick unverified cap (1,000 channels) | Alert at 70% of the cap; Kick verification is applied for before the beta | C | M5 |
| CHT-16 | Viewer impersonation (display name "Streamer") | Show a platform icon and role badges from platform data only; the streamer's own messages are marked by user ID, not name | U | M2 |

## Process and desktop

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| APP-01 | msd crashes | The app restarts it within 2 s; outputs reconnect; the crash report is uploaded | I | M4 |
| APP-02 | **The app (UI) crashes or is closed while live** | **msd keeps streaming** (it is headless); the reopened app reattaches to the live session | I | M4 |
| APP-03 | Two copies of the app opened | The second one attaches to the running msd; never two msd processes | I | M4 |
| APP-04 | Update available while live | Deferred until the session ends | U | M6 |
| APP-05 | Disk full | Logs rotate with a cap; SQLite write failures degrade history only; streaming continues | I | M4 |
| APP-06 | SQLite file corrupt | Detected at start; move it aside, restore the last backup or start fresh; tell the user | I | M4 |
| APP-07 | Keychain locked or access denied | Ask the user; never fall back to plaintext | M | M4 |
| APP-08 | Upgrade from any past version | Migrations are tested from every released schema | I | M4 |
| APP-09 | Downgrade (user reinstalls an older version) | Newer schema detected → refuse with a clear message; never corrupt data | I | M4 |

## Backend and infrastructure

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| BE-01 | msb unreachable | The desktop keeps streaming and keeps Twitch/YouTube chat; only Kick chat and brokered token refresh pause. Tokens are refreshed early so short outages never matter | I | M5 |
| BE-02 | Remote config fetch fails | Use the last-known-good cached config, else built-in defaults | U | M5 |
| BE-03 | **Bad remote config published** | The client validates the schema and rejects invalid config (keeps the last good one); publishing goes through staged rollout | U | M5 |
| BE-04 | Signing key compromised | Clients trust a **keyring** (current + next key); rotate by publishing with the next key and shipping a new next key | U | M5 |
| BE-05 | Postgres down | msb returns 503 for account operations; webhooks are buffered to disk and replayed | I | M5 |
| BE-06 | Deploy of msb | Rolling, one instance at a time; webhooks keep flowing | I | M5 |
| BE-07 | Deploy of cloud relay nodes | Drain: no new streams; existing streams continue until they end; **a deploy never cuts a live stream** | I | v2 |
| BE-08 | Backup corrupted or unrestorable | Caught by the monthly automated restore test, not during an incident | C | M5 |
| BE-09 | Webhook flood or forged webhook | Signature checked before parsing the body; per-source rate limit; idempotent processing | F + U | M5 |

## Platform and business

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| BIZ-01 | Platform API breaking change | The canary fails → an issue opens with the raw request/response → kill switch via remote config if needed → fix in the adapter only | C | M3 |
| BIZ-02 | A platform revokes our app's credentials | Kill switch for that adapter; the UI explains; the other platforms keep working | C + M | M5 |
| BIZ-03 | Twitch enforces the merged-chat rule | The overlay is a **per-session opt-in**, with a warning when Twitch is one of the outputs; the default for Twitch sessions can flip through remote config | U | M4 |
| BIZ-04 | YouTube quota increase denied | Cap YouTube chat usage per session through the global budget; tell users it's in limited mode | U | M3 |
| BIZ-05 | YouTube data retention (30 days) | Chat history is purged per platform by a retention policy (YouTube ≤ 30 days) | U | M4 |
| BIZ-06 | User asks for their data to be deleted (GDPR / YouTube policy) | Delete local history and server-side account data within 30 days; the backend has a deletion job | I | M5 |

## Security

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| SEC-01 | A malicious website calls the localhost API | Rejected: Origin/Host checks + token | I | M2 |
| SEC-02 | Overlay URL leaked (shown on stream by accident) | Read-only token; can be regenerated in one click | U | M4 |
| SEC-03 | Stream key or token appears in logs | Redaction layer in the logger; a test greps logs for known secrets | U | M1 |
| SEC-04 | Tampered update | Updates are signed; the updater verifies before installing | I | M6 |
| SEC-05 | Vulnerable dependency (CVE) | Dependabot update PRs (vcpkg baseline, GitHub Actions) + advisory scan (gap: #4); a patch release within the SLA | C | M0 |

## Maintenance (the maintainer is an agent with no memory between sessions)

| ID | Scenario | Expected behavior | Test | M |
|---|---|---|---|---|
| MNT-01 | A new session starts with no context | CLAUDE.md → ARCHITECTURE → PLATFORMS → open issues is enough to continue | M | M0 |
| MNT-02 | Flaky test | Quarantine with a linked issue within 24 h; never `retry until green`; a quarantined test can't stay > 14 days | CI policy | M0 |
| MNT-03 | Platform fact found wrong | Fix PLATFORMS.md + the remote config default + the fixture in one PR | M | M1 |
| MNT-04 | FFmpeg / Qt / compiler upgrade | Pinned versions; an upgrade PR must pass the full suite + a soak test; Qt stays on LTS | CI | M0 |
| MNT-05 | Field bug that can't be reproduced | The user exports diagnostics; the session recording is replayed with `ms-replay`; the bug becomes a regression test | I | M2 |
