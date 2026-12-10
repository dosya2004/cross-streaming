# ADR-0003: Backend shape (msb)

- **Status:** accepted
- **Date:** 2026-12-09

## Context

Desktop apps can't keep OAuth client secrets or receive webhooks. Kick chat arrives **only** through webhooks, and Twitch refresh tokens for public clients expire after 30 days. We also need accounts, billing, signed remote config, telemetry and, later, cloud relay scheduling. msb faces the internet and is written in C++ (ADR-0001).

## Decision

- One `msb` binary with roles (`--roles=api,webhooks,scheduler`), behind **Caddy**, which handles TLS, HTTP/2, request limits and timeouts. msb speaks plain HTTP on localhost.
- A small in-house router on `ms_net`, with middleware for auth, request ID, rate limiting, size limits and access logs.
- Postgres through **libpqxx on a dedicated thread pool**; coroutines `co_await` the results. Forward-only `.sql` migrations applied by `msb migrate`.
- Login only through Twitch/Google OAuth: no passwords. Opaque random session tokens, stored hashed.
- Remote config is signed with Ed25519 (libsodium); clients trust a keyring (current + next key) so the key can rotate.
- Webhook signatures are checked **per platform**, before the body is parsed: Kick uses RSA-SHA256 with Kick's published public key (cached, refreshed on rotation); Paddle uses HMAC. See PLATFORMS.md.
- **Token broker:** msb is the confidential OAuth client. Twitch tokens for public clients expire after 30 days; brokered ones don't, so streamers don't have to log in again every month. The desktop app works without msb using device-code flow, with that 30-day limit.
- Hardening: nightly libFuzzer on every parser that faces the internet; ASan/UBSan on integration tests; `_FORTIFY_SOURCE=3`, stack protector, stack-clash protection, PIE, full RELRO, libstdc++ hardening mode; distroless, non-root, read-only container with seccomp.
- Deploy: Hetzner VM + Docker Compose, defined in OpenTofu. No Kubernetes until load requires it.

## Alternatives rejected

- **A web framework (Drogon, userver):** see ADR-0002.
- **Async libpq wrapper:** more code to maintain for no benefit at our load.
- **JWT sessions:** harder to revoke, and more library surface.

## Consequences

- TLS and HTTP/2 parsing stay out of our code.
- The database pool size limits throughput. Telemetry ingestion must be batched.
