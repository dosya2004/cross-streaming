# ADR-0005: Platform facts are data, not code

- **Status:** accepted
- **Date:** 2026-12-10

## Context

Rate limits, quota costs, codec rules, bitrate caps, endpoints and policy rules change on the platforms' schedule, not ours. A verification pass on 2026-12-09 found several assumptions in our first design were wrong or incomplete (YouTube push chat, Kick webhooks-only chat, Twitch 30-day public-client tokens, Kick H.264-only). Some facts are only confirmed by third parties.

## Decision

1. Every platform fact lives in `docs/PLATFORMS.md` with its value, source, confidence level and last-verified date.
2. Code reads these values from **remote config** (signed, with a last-known-good cache and built-in defaults). Built-in defaults are generated from the same values.
3. Facts marked ⚠ (unverified) must be confirmed by a test against the real API, usually a canary, before a feature depends on them in production.
4. A fact found wrong is fixed in PLATFORMS.md, the remote config default and the affected fixtures in one PR.

## Alternatives rejected

- **Constants in code:** every platform change would need a release, and users stay on old versions for weeks.
- **Facts only in code comments:** not reviewable as a set, no confidence tracking.

## Consequences

- Most platform changes are fixed in minutes through remote config.
- Remote config becomes critical: it must be signed, validated and staged (SCENARIOS BE-02..04).
