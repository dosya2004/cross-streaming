# cross-streaming

Stream once from OBS, go live on Twitch, YouTube and Kick at the same time, and run all their chats as **one unified chat**: read it in one place, reply to every platform at once, moderate across platforms, and show it in your stream as an overlay.

> Status: **M0** (foundations). Nothing streams yet: `msd` only answers `--version` and `--help`. See [docs/ROADMAP.md](docs/ROADMAP.md).

## Build

```
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

Needs vcpkg (`VCPKG_ROOT`), Ninja and pkg-config. Requirements and details: [CLAUDE.md](CLAUDE.md#build-and-test).

## How it works

```
OBS ──RTMP──▶ msd ──RTMP (no re-encoding)──▶ Twitch / YouTube / Kick
                 ◀──chat APIs──▶ unified chat ──▶ desktop app + OBS overlay
```

- **msd**: headless C++ core (relay + chat). It runs on the streamer's PC (free tier) or on our servers (paid cloud relay).
- **app**: Qt 6 desktop app, a client of msd.
- **msb**: C++ backend (OAuth broker, webhooks, accounts, billing, remote config).

## Docs

- [Architecture](docs/ARCHITECTURE.md)
- [Roadmap and checkpoints](docs/ROADMAP.md)
- [Architecture decisions (ADRs)](docs/adr/)
- [Maintainer guide](CLAUDE.md)
