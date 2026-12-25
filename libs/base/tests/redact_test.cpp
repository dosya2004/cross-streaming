#include "ms/base/redact.hpp"

#include <gtest/gtest.h>

#include <string>
#include <thread>
#include <vector>

namespace {

using ms::Redactor;

TEST(SensitiveKey, Words) {
    for (const auto* key : {"token",        "access_token",  "refresh_token",
                            "id_token",     "accessToken",   "client_secret",
                            "clientSecret", "password",      "stream_key",
                            "streamKey",    "STREAM_KEY",    "X-Api-Key",
                            "APIKey",       "apikey",        "cookie",
                            "Set-Cookie",   "signature",     "Twitch-Eventsub-Message-Signature",
                            "credentials",  "Authorization", "passphrase",
                            "user.password"}) {
        EXPECT_TRUE(Redactor::is_sensitive_key(key)) << key;
    }
}

TEST(SensitiveKey, ExactNames) {
    for (const auto* key : {"code", "CODE", "sig", "pwd", "auth", "streamid"}) {
        EXPECT_TRUE(Redactor::is_sensitive_key(key)) << key;
    }
}

TEST(SensitiveKey, WordsAreWhole) {
    for (const auto* key : {"keyframe_interval", "keyframes", "monkey", "status_code", "exit_code",
                            "error_code", "author", "authority", "tokenizer", "port", "platform",
                            "bitrate_kbps", "session", "client_id", ""}) {
        EXPECT_FALSE(Redactor::is_sensitive_key(key)) << key;
    }
}

TEST(Redactor, RegisteredSecretsAreCutEverywhere) {
    Redactor r;
    r.add_secret("live_123456789_abcdefghij");
    EXPECT_EQ(r.scrub("failed with key live_123456789_abcdefghij, retrying"),
              "failed with key [secret], retrying");
    EXPECT_EQ(r.scrub("live_123456789_abcdefghijlive_123456789_abcdefghij"), "[secret][secret]");
}

TEST(Redactor, ShortValuesAreNotRegistered) {
    Redactor r;
    r.add_secret("1234567");  // shorter than kMinSecretLength: would match normal text
    EXPECT_EQ(r.scrub("port 1234567"), "port 1234567");
}

TEST(Redactor, LongerSecretGoesFirst) {
    Redactor r;
    r.add_secret("abcdefgh");
    r.add_secret("abcdefgh-and-more");
    // If the short one went first, "-and-more" would be left behind.
    EXPECT_EQ(r.scrub("x abcdefgh-and-more y"), "x [secret] y");
}

TEST(Redactor, OldestSecretIsDroppedAtCapacity) {
    Redactor r;
    for (std::size_t i = 0; i <= Redactor::kMaxSecrets; ++i) {
        r.add_secret("secret-value-" + std::to_string(i));
    }
    EXPECT_EQ(r.scrub("secret-value-0"), "secret-value-0");
    EXPECT_EQ(r.scrub("secret-value-1"), "[secret]");
    EXPECT_EQ(r.scrub("secret-value-1024"), "[secret]");
}

TEST(Redactor, StreamUrlPaths) {
    const Redactor r;
    EXPECT_EQ(r.scrub("rtmps://ingest.example.com:443/app/sk_us-west_ABC"),
              "rtmps://ingest.example.com:443/app/[secret]");
    EXPECT_EQ(r.scrub("Opening rtmp://live.example.tv/app/live_1_x/extra for writing"),
              "Opening rtmp://live.example.tv/app/[secret] for writing");
    EXPECT_EQ(r.scrub("rtmp://host/onlykey"), "rtmp://host/[secret]");
    EXPECT_EQ(r.scrub("rtmp://host/app/"), "rtmp://host/app/");
    EXPECT_EQ(r.scrub("rtmp://127.0.0.1:1935"), "rtmp://127.0.0.1:1935");
    EXPECT_EQ(r.scrub("RTMP://HOST/APP/KEY"), "RTMP://HOST/APP/[secret]");
    EXPECT_EQ(r.scrub("'rtmp://a/b/c' and \"rtmp://d/e/f\""),
              "'rtmp://a/b/[secret]' and \"rtmp://d/e/[secret]\"");
}

TEST(Redactor, OtherUrlPathsAreKept) {
    const Redactor r;
    EXPECT_EQ(r.scrub("GET https://api.example.com/helix/streams/key failed"),
              "GET https://api.example.com/helix/streams/key failed");
}

TEST(Redactor, UrlCredentials) {
    const Redactor r;
    EXPECT_EQ(r.scrub("https://user:hunter2@example.com/x"), "https://[secret]@example.com/x");
    EXPECT_EQ(r.scrub("rtmp://u:p@host/app/key"), "rtmp://[secret]@host/app/[secret]");
}

TEST(Redactor, SensitiveParameters) {
    const Redactor r;
    EXPECT_EQ(r.scrub("https://x.example/cb?code=abc123&state=xyz"),
              "https://x.example/cb?code=[secret]&state=xyz");
    EXPECT_EQ(r.scrub("grant_type=refresh_token&refresh_token=r1&client_secret=s2"),
              "grant_type=refresh_token&refresh_token=[secret]&client_secret=[secret]");
    EXPECT_EQ(r.scrub("srt://host:9000?streamid=abc&passphrase=def&latency=200"),
              "srt://host:9000?streamid=[secret]&passphrase=[secret]&latency=200");
    EXPECT_EQ(r.scrub("token=a==b"), "token=[secret]");  // '=' inside a value
    EXPECT_EQ(r.scrub("status_code=401 keyframe_interval=2"),
              "status_code=401 keyframe_interval=2");
    EXPECT_EQ(r.scrub("a==b"), "a==b");
    EXPECT_EQ(r.scrub("token="), "token=");
}

TEST(Redactor, JsonMembers) {
    const Redactor r;
    EXPECT_EQ(r.scrub(R"({"access_token":"abc","expires_in":3600,"token_type":"bearer"})"),
              R"({"access_token":"[secret]","expires_in":3600,"token_type":"[secret]"})");
    EXPECT_EQ(r.scrub(R"({"error": "invalid", "client_secret" : "x\"y"})"),
              R"({"error": "invalid", "client_secret" : "[secret]"})");
    // A value that looks like a member name is not taken for one.
    EXPECT_EQ(r.scrub(R"({"note":"token","x":"y"})"), R"({"note":"token","x":"y"})");
    EXPECT_EQ(r.scrub(R"("password":"unterminated)"), R"("password":"[secret])");
}

TEST(Redactor, BearerTokens) {
    const Redactor r;
    EXPECT_EQ(r.scrub("Authorization: Bearer abc.def-ghi"), "Authorization: Bearer [secret]");
    EXPECT_EQ(r.scrub("bearer   xyz=="), "bearer   [secret]");
    EXPECT_EQ(r.scrub("the bearer"), "the bearer");
    EXPECT_EQ(r.scrub("forbearer x"), "forbearer x");
}

TEST(Redactor, OrdinaryTextIsUntouched) {
    const Redactor r;
    for (const auto* text : {"", "ingest connected", "bitrate=6000 fps=60", "a \"quoted\" word",
                             "Connection to tcp://127.0.0.1:1935 failed: Connection refused"}) {
        EXPECT_EQ(r.scrub(text), text);
    }
}

TEST(Redactor, ConcurrentAddAndScrub) {
    Redactor r;
    std::vector<std::thread> threads;
    threads.reserve(4);
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&r, t] {
            for (int i = 0; i < 200; ++i) {
                r.add_secret("thread-" + std::to_string(t) + "-secret-" + std::to_string(i));
                const auto out = r.scrub("x thread-" + std::to_string(t) + "-secret-" +
                                         std::to_string(i) + " y");
                EXPECT_EQ(out, "x [secret] y");
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }
}

}  // namespace
