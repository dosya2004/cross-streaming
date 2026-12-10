# ADR-0006: Chat delivery semantics

- **Status:** accepted
- **Date:** 2026-12-10

## Context

Platforms deliver chat differently: Twitch EventSub WebSocket (no replay after a disconnect), YouTube streamList (resumable with a page token), Kick webhooks (at least once, retried, unsubscribed after a day of failures). Streamers trust the unified chat only if it never silently loses or duplicates messages.

## Decision

**Inbound**
- At-least-once into the chat hub; **deduplicate** by `(platform, platform_msg_id)` in a bounded LRU.
- When a provider has a delivery gap it can't recover (Twitch reconnect, our msb outage), insert a **gap marker** event with its duration. Never pretend nothing was missed.
- Resume from a cursor where the platform supports it.
- Order: receive time across platforms, platform order within one platform.

**Outbound**
- One user send → one job per selected platform, each with its own result: `queued`, `sent`, `failed(reason)`. The UI shows the result per platform.
- Per-platform token-bucket limiter. Jobs older than a configurable age are dropped, not sent late.
- Echo suppression by the returned `platform_msg_id`, with a fallback match on (self, text hash, 10 s).

**Flow control**
- Bounded queues everywhere. Under a flood, the overlay samples and the UI virtualizes, but the hub never drops moderation events (deletions, bans).

## Alternatives rejected

- **Exactly-once:** impossible across platforms we don't control.
- **Silent best effort:** gaps would look like a bug in our app.

## Consequences

- Every adapter must report gaps and support dedup keys.
- Tests cover reconnect, duplicate and flood behavior with recorded payloads (SCENARIOS CHT-01..03, CHT-09).
