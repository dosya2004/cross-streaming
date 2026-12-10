# Platform facts register

Everything we assume about Twitch, YouTube and Kick lives here, with its source and how well it is verified. **Code never hardcodes these values.** Limits and endpoints come from remote config (ADR-0005), whose defaults are taken from this file.

Confidence levels:
- **official**: stated in the platform's own docs
- **3rd-party**: consistent reports from SDKs, forums or guides, not confirmed in official docs
- **unverified**: plausible, needs a test against the real API (marked ⚠)

Re-verify: weekly changelog review, the daily canaries, and before each milestone that depends on a fact. Update `last verified` when you do.

## Twitch

| Fact | Value | Confidence | Source | Last verified | Used by |
|---|---|---|---|---|---|
| Chat read | EventSub `channel.chat.message` (WebSocket transport for desktop) | official | [Twitch chat on EventSub](https://discuss.dev.twitch.com/t/available-today-twitch-chat-on-eventsub-an-api-for-sending-chat-and-the-conduit-transport-method-for-eventsub/54596) | 2026-12-09 | ms_platform/twitch |
| Chat send | Helix Send Chat Message; a user token needs `user:write:chat` | official | [Twitch chat docs](https://dev.twitch.tv/docs/irc) | 2026-12-09 | ms_platform/twitch |
| Send rate limit | Separate bucket from Helix. About 20 msgs / 30 s for normal users, higher for mod/broadcaster ⚠ | 3rd-party | [forum](https://discuss.dev.twitch.tv/t/real-message-rate-limit/35405) | 2026-12-09 | remote config `twitch.send_rate` |
| EventSub WS limits | About 3 connections and 300 subscriptions per user token ⚠ | 3rd-party | [EventSub WS docs](https://dev.twitch.tv/docs/eventsub/handling-websocket-events/) | 2026-12-09 | ms_platform/twitch |
| Public-client refresh tokens | **Expire 30 days after issue**; refresh may rotate the token, so always store the new one | official | [Refresh tokens](https://dev.twitch.tv/docs/authentication/refresh-tokens/) | 2026-12-09 | token broker (ADR-0003) |
| Confidential-client refresh tokens | Generally do not expire | official | same | 2026-12-09 | msb token broker |
| Simulcasting | Allowed since Oct 2023. Twitch quality must be ≥ other platforms; don't push viewers off Twitch | 3rd-party (summaries of official guidelines) | [Restream summary](https://restream.io/blog/twitch-multistreaming-rules-explained/) | 2026-12-09 | orchestrator, transform stage |
| **Merged chat in the Twitch broadcast** | The written guidelines prohibited it. Reports say enforcement was relaxed in 2026, but the text may be unchanged ⚠ **product risk** | 3rd-party | [Streams Charts 2026](https://streamscharts.com/news/multistreaming-guide-2026-rules-explained) | 2026-12-09 | overlay compliance setting |
| Max broadcast length | Long streams may be cut by the platform ⚠ (value to verify) | unverified | — | — | orchestrator rollover |
| Codecs | H.264. HEVC 1440p through Enhanced Broadcasting (multitrack); AV1 beta ⚠ | 3rd-party | [Fora Soft RTMP 2026](https://www.forasoft.com/learn/video-streaming/articles-streaming/rtmp-2026-status) | 2026-12-09 | preflight |

## YouTube

| Fact | Value | Confidence | Source | Last verified | Used by |
|---|---|---|---|---|---|
| Chat read | **`liveChatMessages.streamList`** (server push). Use it instead of polling `list` | official | [streamList](https://developers.google.com/youtube/v3/live/docs/liveChatMessages/streamList) | 2026-12-09 | ms_platform/youtube |
| streamList cost | 5 units. Per connection (reconnects cost again) ⚠ | official cost, 3rd-party billing model | [Quota calculator](https://developers.google.com/youtube/v3/determine_quota_cost) | 2026-12-09 | quota tracker |
| Quota | 10,000 units/day **per Google Cloud project, shared by all users**; resets at midnight Pacific | official | same | 2026-12-09 | global quota budget |
| Data retention | Non-metric API data (comment text, names) must be refreshed or deleted within **30 days**; delete on user request within 30 days | official | [Developer policies guide](https://developers.google.com/youtube/terms/developer-policies-guide) | 2026-12-09 | chat history retention |
| Chat binding | `liveChatId` belongs to a **broadcast**; a new broadcast means a new chat ID | official | YouTube Live API | 2026-12-09 | orchestrator |
| Codecs | H.264, HEVC, AV1 (AV1/HEVC over Enhanced RTMP) | 3rd-party | [Fora Soft RTMP 2026](https://www.forasoft.com/learn/video-streaming/articles-streaming/rtmp-2026-status) | 2026-12-09 | preflight |

## Kick

| Fact | Value | Confidence | Source | Last verified | Used by |
|---|---|---|---|---|---|
| OAuth | OAuth 2.1 with PKCE S256 at id.kick.com; identity from `/public/v1/users` | 3rd-party | [rafflink issue](https://github.com/vengex-org/rafflink/issues/58) | 2026-12-09 | ms_platform/kick |
| **Chat read** | **Webhooks only** (`chat.message.sent`). No public WebSocket | 3rd-party (consistent) | same | 2026-12-09 | msb webhooks |
| Webhook signature | RSA PKCS#1 v1.5 + SHA-256 over `msg_id.timestamp.body`; public key from `/public/v1/public-key` (may rotate) | 3rd-party, one source says Ed25519 ⚠ | [KickDevDocs](https://github.com/kickengineering/kickdevdocs/blob/main/events/webhook-security.md), [kickcom.py](https://predaaa.github.io/kickcom.py/webhooks/setup/) | 2026-12-09 | msb webhooks |
| Delivery | At least once; deduplicate by `Kick-Event-Message-Id` | 3rd-party | rafflink | 2026-12-09 | msb webhooks |
| **Auto-unsubscribe** | If delivery fails for **more than 1 day**, Kick unsubscribes the app from the event | 3rd-party | kickcom.py | 2026-12-09 | msb availability SLO |
| **Unverified app cap** | **1,000** `chat.message.sent` subscriptions; verification is requested from developers@kick.com | 3rd-party | rafflink | 2026-12-09 | growth limit |
| Ingest | **RTMPS** (TLS) | official (help center) | [Kick help](https://help.kick.com/en/articles/7066931-how-to-stream-on-kick-com) | 2026-12-09 | ms_media output |
| Encoding | **H.264 only**, 1–8 Mbps, **2 s keyframes**, CBR, up to 60 fps | official (help center) | same | 2026-12-09 | preflight |
| Stream key via API | Needs `streamkey:read` on an owned channel ⚠ | 3rd-party | — | 2026-12-09 | orchestrator |

## Passthrough: the intersection rule

With passthrough, one encoded stream goes to every platform, so OBS settings must satisfy **all selected platforms at once**. The preflight check computes the intersection from this register:

| Setting | Twitch | YouTube | Kick | Intersection |
|---|---|---|---|---|
| Video codec | H.264 (HEVC via multitrack) | H.264 / HEVC / AV1 | H.264 | **H.264** if Kick or Twitch is included |
| Max bitrate | (verify) | high | 8 Mbps | the minimum of those selected |
| Keyframe interval | 2 s recommended | ≤ 4 s | 2 s | **2 s** |
| Rate control | CBR recommended | either | CBR | **CBR** |

If the ingest doesn't fit, preflight refuses to go live and tells the streamer the exact OBS settings to use. Per-output transcoding (later) is the only way to send different settings to different platforms, and the transform stage must keep **Twitch quality ≥ every other output**.

## Tools and libraries

| Fact | Value | Confidence | Source | Used by |
|---|---|---|---|---|
| FFmpeg RTMP `listen` | Single client, exits after disconnect; multi-client mode is buggy; `rtmps` listen is not supported | official docs + trac | [trac #11132](https://trac.ffmpeg.org/ticket/11132) | IIngest (re-arm loop) |
| FFmpeg Enhanced RTMP | Supported in `rtmpproto` since 2023 (`rtmp_enhanced_codecs`) | official commit | [commit](https://ffmpeg.org/pipermail/ffmpeg-cvslog/2023-September/138697.html) | ms_media |
| FFmpeg RTMPS output | Needs FFmpeg built with TLS (OpenSSL) | — | vcpkg feature | build |
