#include "ms/base/log.hpp"

#include "ms/base/clock.hpp"
#include "ms/base/log_sinks.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;
using ms::log::Level;
using ms::log::Logger;
using ms::log::Personal;
using ms::log::Secret;

class LogTest : public ::testing::Test {
protected:
    std::shared_ptr<ms::FakeClock> clock = std::make_shared<ms::FakeClock>();
    std::shared_ptr<ms::log::MemorySink> sink = std::make_shared<ms::log::MemorySink>();
    std::shared_ptr<ms::log::LogCore> core =
        std::make_shared<ms::log::LogCore>(sink, clock, Level::Trace);
    Logger log{core, "ingest"};

    [[nodiscard]] std::string last() const {
        const auto lines = sink->lines();
        return lines.empty() ? std::string() : lines.back();
    }
};

TEST_F(LogTest, WritesOneJsonObjectPerLine) {
    log.info("ingest.port_in_use", {{"port", 1935}, {"fallback", 1936}});
    EXPECT_EQ(last(), R"({"ts":"2026-01-01T00:00:00.000Z","lvl":"info","comp":"ingest",)"
                      R"("ev":"ingest.port_in_use","port":1935,"fallback":1936})");
}

TEST_F(LogTest, TimestampComesFromTheInjectedClock) {
    clock->advance(25h + 1min + 2s + 345ms + 999us);
    log.warn("x");
    EXPECT_EQ(last().substr(0, 32), R"({"ts":"2026-01-02T01:01:02.345Z")");
}

TEST_F(LogTest, ValueTypes) {
    const std::string owned = "owned";
    const char* null_text = nullptr;
    log.info("types", {{"s", "text"},
                       {"o", owned},
                       {"n", null_text},
                       {"i", -5},
                       {"u", std::uint64_t{18'446'744'073'709'551'615U}},
                       {"small", std::int8_t{-3}},
                       {"d", 0.25},
                       {"nan", std::numeric_limits<double>::quiet_NaN()},
                       {"inf", std::numeric_limits<double>::infinity()},
                       {"t", true},
                       {"f", false}});
    EXPECT_NE(last().find(R"x("s":"text","o":"owned","n":"(null)","i":-5,)x"
                          R"("u":18446744073709551615,"small":-3,"d":0.25,)"
                          R"("nan":null,"inf":null,"t":true,"f":false})"),
              std::string::npos)
        << last();
}

TEST_F(LogTest, StringsAreEscaped) {
    log.error("x", {{"msg", "line1\nline2 \"quoted\""}});
    EXPECT_NE(last().find(R"("msg":"line1\nline2 \"quoted\"")"), std::string::npos) << last();
}

TEST_F(LogTest, LevelFiltering) {
    core->set_level(Level::Warn);
    log.debug("dropped");
    log.info("dropped");
    log.warn("kept");
    log.critical("kept");
    EXPECT_EQ(sink->lines().size(), 2U);
    EXPECT_FALSE(log.enabled(Level::Info));
    EXPECT_TRUE(log.enabled(Level::Error));

    core->set_level(Level::Off);
    log.critical("dropped");
    EXPECT_EQ(sink->lines().size(), 2U);
}

TEST_F(LogTest, OffIsNeverALevelToLogAt) {
    log.log(Level::Off, "x");
    EXPECT_TRUE(sink->lines().empty());
}

TEST_F(LogTest, DefaultLoggerDiscards) {
    const Logger none;
    EXPECT_FALSE(none.enabled(Level::Critical));
    none.critical("nothing");  // must not crash
    const auto child = none.child("x").with({{"a", 1}});
    child.info("nothing");
    EXPECT_TRUE(sink->lines().empty());
}

TEST_F(LogTest, ChildAndContext) {
    const auto rtmp = log.child("rtmp").with({{"session", "s-42"}, {"platform", "kick"}});
    rtmp.info("ingest.connected", {{"fps", 60}});
    EXPECT_NE(last().find(R"("comp":"ingest.rtmp","ev":"ingest.connected",)"
                          R"("session":"s-42","platform":"kick","fps":60})"),
              std::string::npos)
        << last();
    // The parent is unchanged.
    log.info("y");
    EXPECT_EQ(last().find("session"), std::string::npos);
}

TEST_F(LogTest, ReservedKeysAreRenamed) {
    log.info("real", {{"ev", "fake"}, {"ts", 1}});
    EXPECT_NE(last().find(R"("ev":"real","_ev":"fake","_ts":1})"), std::string::npos) << last();
}

TEST_F(LogTest, LongValuesAreCutAtACharacterBoundary) {
    // 'é' is two bytes, so the 4096-byte limit falls inside a character.
    std::string text = "a";
    for (int i = 0; i < 3000; ++i) {
        text += "é";
    }
    log.info("x", {{"v", text}});
    const auto line = last();
    EXPECT_LT(line.size(), 4300U);
    EXPECT_NE(line.find("...[+1906 bytes]"), std::string::npos) << line.substr(line.size() - 40);
    EXPECT_EQ(line.find("\\ufffd"), std::string::npos);  // no broken character
}

TEST(LogLevel, NamesRoundTrip) {
    for (const auto level : {Level::Trace, Level::Debug, Level::Info, Level::Warn, Level::Error,
                             Level::Critical, Level::Off}) {
        EXPECT_EQ(ms::log::parse_level(ms::log::to_string(level)), level);
    }
    EXPECT_EQ(ms::log::parse_level("warning"), Level::Warn);
    EXPECT_EQ(ms::log::parse_level("INFO"), std::nullopt);
    EXPECT_EQ(ms::log::parse_level(""), std::nullopt);
}

TEST(LogCore, NullSinkAndClockAreReplaced) {
    const auto core = std::make_shared<ms::log::LogCore>(nullptr, nullptr);
    const Logger log(core, "x");
    log.critical("goes nowhere");  // must not crash
    EXPECT_EQ(core->level(), Level::Info);
}

// --- SEC-03: secrets never reach the log --------------------------------------------

constexpr std::string_view kStreamKey = "live_987654321_QwErTyUiOpAsDfGh";
constexpr std::string_view kToken = "oauth-token-zx81spectrum";
constexpr std::string_view kUsername = "some_viewer_name";
constexpr std::string_view kChat = "my phone is 555-0100";

TEST_F(LogTest, SEC03_TypedSecretsAndPersonalDataAreNeverPrinted) {
    log.info("chat.received", {{"user", Personal{kUsername}}, {"text", Personal{kChat}}});
    log.info("auth.refreshed", {{"value", Secret{kToken}}});
    const auto text = sink->text();
    EXPECT_EQ(text.find(kUsername), std::string::npos);
    EXPECT_EQ(text.find(kChat), std::string::npos);
    EXPECT_EQ(text.find(kToken), std::string::npos);
    EXPECT_NE(text.find(R"("user":"[personal]","text":"[personal]")"), std::string::npos);
    EXPECT_NE(text.find(R"("value":"[secret]")"), std::string::npos);
}

TEST_F(LogTest, SEC03_SensitiveKeysAreRedactedWhateverTheType) {
    log.info("x", {{"stream_key", kStreamKey}, {"accessToken", kToken}, {"code", 987654}});
    const auto line = last();
    EXPECT_EQ(line.find(kStreamKey), std::string::npos);
    EXPECT_EQ(line.find(kToken), std::string::npos);
    EXPECT_EQ(line.find("987654"), std::string::npos);
    EXPECT_NE(line.find(R"("stream_key":"[secret]","accessToken":"[secret]")"), std::string::npos)
        << line;
}

TEST_F(LogTest, SEC03_RegisteredSecretsAreCutFromEveryPartOfTheLine) {
    // A secret bound to a logger before it was registered, in an innocent-looking field,
    // inside a URL and inside free text.
    const auto bound = log.with({{"note", kToken}});
    core->redactor().add_secret(kStreamKey);
    core->redactor().add_secret(kToken);
    bound.info("x");
    log.error("media.output_failed",
              {{"url", std::string("rtmps://ingest.example.com/app/").append(kStreamKey)},
               {"detail", std::string("server said: bad key ").append(kStreamKey)},
               {"error_body", std::string(R"({"message":"token )").append(kToken).append("\"}")}});
    const auto text = sink->text();
    EXPECT_EQ(text.find(kStreamKey), std::string::npos) << text;
    EXPECT_EQ(text.find(kToken), std::string::npos) << text;
    // Enough is left to debug with.
    EXPECT_NE(text.find("rtmps://ingest.example.com/app/[secret]"), std::string::npos) << text;
}

TEST_F(LogTest, SEC03_UnregisteredSecretsInLibraryMessagesAreCaughtByPatterns) {
    log.error("media.libav", {{"msg", std::string("Error opening rtmp://live.example.tv/app/")
                                          .append(kStreamKey)
                                          .append(": I/O error")},
                              {"req", std::string("POST /token?client_secret=")
                                          .append(kToken)
                                          .append(" Authorization: Bearer ")
                                          .append(kToken)}});
    const auto line = last();
    EXPECT_EQ(line.find(kStreamKey), std::string::npos) << line;
    EXPECT_EQ(line.find(kToken), std::string::npos) << line;
}

TEST(LogConcurrency, ManyThreadsOneCore) {
    auto clock = std::make_shared<ms::FakeClock>();
    auto sink = std::make_shared<ms::log::MemorySink>();
    auto core = std::make_shared<ms::log::LogCore>(sink, clock);
    const Logger log(core, "t");
    constexpr int kThreads = 8;
    constexpr int kLines = 500;
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t] {
            const auto mine = log.with({{"thread", t}});
            for (int i = 0; i < kLines; ++i) {
                mine.info("tick", {{"i", i}});
                if (i % 100 == 0) {
                    core->set_level(i % 200 == 0 ? Level::Info : Level::Debug);
                    core->redactor().add_secret("thread-secret-" + std::to_string(t * 1000 + i));
                }
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }
    EXPECT_EQ(sink->lines().size(), static_cast<std::size_t>(kThreads * kLines));
}

}  // namespace
