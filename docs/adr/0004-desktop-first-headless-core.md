# ADR-0004: Standalone desktop app with a headless core, not an OBS plugin

- **Status:** accepted
- **Date:** 2026-12-09

## Context

Plugins link against libobs, which is GPL, so a plugin would force the product to be open source. We also want a paid cloud relay that runs the same core on servers.

## Decision

- `msd` is a headless core with no Qt and a versioned local API. The Qt desktop app, the overlay and the future remote UI are all clients of it.
- On desktop, the app supervises msd. In the cloud tier, the same msd runs one container per stream.
- A small OBS dock can come later as a thin client of the API.

## Alternatives rejected

- **OBS plugin only:** GPL, and no path to the cloud tier.
- **Core inside the Qt process:** a UI crash would kill the live stream, and the core couldn't run headless.

## Consequences

- The cloud tier reuses the core almost unchanged.
- The app ↔ msd protocol must be versioned with capability negotiation (N-1 supported).
- The local API is a security boundary (see the local API section of ARCHITECTURE.md).
