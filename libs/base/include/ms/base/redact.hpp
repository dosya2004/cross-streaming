#pragma once

// Keeps secrets out of logs (CLAUDE.md invariant 11, SCENARIOS SEC-03).
//
// The logger has three layers; this class is the second and third.
//  1. Types. Callers wrap tokens and keys in log::Secret, and chat text and usernames
//     in log::Personal. They are never printed. This is the layer that must hold.
//  2. Known values. When a stream key or token is loaded, its owner registers it here
//     with add_secret(); it is then cut out of every log line, wherever it appears.
//  3. Patterns, for text we don't control (libav messages, server error bodies):
//     - credentials in URLs:            rtmp://user:pass@host     -> rtmp://[secret]@host
//     - stream paths of RTMP/SRT URLs:  rtmps://host/app/KEY      -> rtmps://host/app/[secret]
//     - sensitive parameters:           ?access_token=abc&x=1     -> ?access_token=[secret]&x=1
//     - sensitive JSON members:         "client_secret": "abc"    -> "client_secret": "[secret]"
//     - bearer tokens:                  Bearer abc                -> Bearer [secret]
//
// Patterns are a safety net, not a guarantee: they only know generic shapes, never
// platform-specific key formats (those are platform facts, CLAUDE.md invariant 12).

#include <cstddef>
#include <cstdint>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ms {

class Redactor {
public:
    static constexpr std::string_view kSecretMarker = "[secret]";

    // Registered values shorter than this are ignored: they would match ordinary text.
    // Short secrets (PINs, codes) must be passed as log::Secret.
    static constexpr std::size_t kMinSecretLength = 8;

    // At most this many registered values are kept; the oldest goes first. Tokens are
    // refreshed every few hours, so old ones are expired by the time they are dropped.
    static constexpr std::size_t kMaxSecrets = 1024;

    Redactor() = default;
    Redactor(const Redactor&) = delete;
    Redactor& operator=(const Redactor&) = delete;
    Redactor(Redactor&&) = delete;
    Redactor& operator=(Redactor&&) = delete;
    ~Redactor() = default;

    // Registers a value that must never appear in a log line. Thread-safe.
    void add_secret(std::string_view value);

    // All three layers' text rules: registered values, then patterns.
    [[nodiscard]] std::string scrub(std::string_view text) const;

    // Only the registered values, in place. The logger runs this over each finished line
    // as a last net.
    void scrub_registered(std::string& text) const;

    // True for names of fields, parameters and JSON members that hold secrets:
    // any word token, secret, password, key, cookie, signature, credential(s) or
    // authorization in snake_case, kebab-case, dot.case or camelCase
    // ("access_token", "streamKey", "X-Api-Key"), and a few exact names ("code", "sig").
    // Words are whole: "keyframe_interval" and "status_code" are not sensitive.
    [[nodiscard]] static bool is_sensitive_key(std::string_view key) noexcept;

private:
    struct Entry {
        std::string value;
        std::uint64_t seq = 0;
    };

    mutable std::shared_mutex mutex_;
    std::vector<Entry> secrets_;  // longest first, so a secret inside another goes last
    std::uint64_t next_seq_ = 0;
};

}  // namespace ms
