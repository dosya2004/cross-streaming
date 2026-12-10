# ADR-0002: One network stack, Boost.Asio + Beast, for everything

- **Status:** accepted
- **Date:** 2026-12-09

## Context

msd, the desktop app's API, the backend and the tools all need HTTP and WebSocket clients and servers. Components run as actors on Asio strands, so a blocking call freezes a strand.

## Decision

`ms_net` wraps Boost.Beast once and provides `HttpClient`, `WsClient`, an HTTP/WS server and a router, all with C++20 coroutines and TLS through OpenSSL. Logic depends only on the interfaces, and tests use fakes.

## Alternatives rejected

- **cpr / libcurl:** blocking, which conflicts with strands; libcurl's multi interface with Asio is complex.
- **Drogon:** has its own event loop (trantor), so there would be two async models.
- **userver:** heavy, Linux-focused, with its own coroutine engine.

## Consequences

- One async model, one TLS setup, one place to fix network bugs.
- We write connection pooling, timeouts, redirects and retry ourselves, which is about one week in M0.
