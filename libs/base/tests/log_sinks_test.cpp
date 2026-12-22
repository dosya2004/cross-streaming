#include "ms/base/log_sinks.hpp"

#include "ms/base/clock.hpp"
#include "ms/base/log.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using ms::log::AsyncSinkOptions;
using ms::log::Level;

// A fresh directory per test. CTest runs tests in parallel processes.
fs::path test_dir() {
    const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
    auto dir = fs::path(::testing::TempDir()) / "ms_log_sinks" /
               (std::string(info->test_suite_name()) + "." + info->name());
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::vector<std::string> read_lines(const fs::path& file) {
    std::ifstream in(file);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}

TEST(AsyncSink, WritesLinesToAFileAndDrainsOnDestruction) {
    const auto file = test_dir() / "msd.log";
    {
        auto sink = ms::log::make_async_sink({.to_stderr = false, .file = file});
        ASSERT_TRUE(sink.has_value()) << sink.error().code << ": " << sink.error().message;
        auto core = std::make_shared<ms::log::LogCore>(*sink, std::make_shared<ms::FakeClock>());
        const ms::log::Logger log(core, "test");
        for (int i = 0; i < 1000; ++i) {
            log.info("line", {{"i", i}});
        }
        EXPECT_EQ((*sink)->dropped(), 0U);
    }  // the last owner goes: everything queued must be on disk
    const auto lines = read_lines(file);
    ASSERT_EQ(lines.size(), 1000U);
    EXPECT_EQ(lines.front(),
              R"({"ts":"2026-01-01T00:00:00.000Z","lvl":"info","comp":"test","ev":"line","i":0})");
    EXPECT_NE(lines.back().find(R"("i":999})"), std::string::npos);
}

// A log directory under a non-ASCII user name (C:\Users\Пользователь\...). On Windows this
// needs spdlog's wide file names (cmake/triplets/x64-windows-ms.cmake).
TEST(AsyncSink, OpensANonAsciiPath) {
    const auto file = test_dir() / fs::path(u8"журнал") / "msd.log";
    {
        auto sink = ms::log::make_async_sink({.to_stderr = false, .file = file});
        ASSERT_TRUE(sink.has_value()) << sink.error().code << ": " << sink.error().message;
        (*sink)->write(Level::Info, "x");
    }
    EXPECT_EQ(read_lines(file), std::vector<std::string>{"x"});
}

TEST(AsyncSink, RotatesBySize) {
    const auto dir = test_dir();
    const auto file = dir / "msd.log";
    {
        auto sink = ms::log::make_async_sink(
            {.to_stderr = false, .file = file, .max_file_bytes = 4096, .max_files = 2});
        ASSERT_TRUE(sink.has_value());
        const std::string line(100, 'x');
        for (int i = 0; i < 200; ++i) {
            (*sink)->write(Level::Info, line);
        }
    }
    EXPECT_TRUE(fs::exists(dir / "msd.1.log"));
    EXPECT_TRUE(fs::exists(dir / "msd.2.log"));
    EXPECT_FALSE(fs::exists(dir / "msd.3.log"));
    EXPECT_LE(fs::file_size(file), 4096U);
}

TEST(AsyncSink, RejectsBadOptions) {
    AsyncSinkOptions no_destination;
    no_destination.to_stderr = false;
    auto none = ms::log::make_async_sink(no_destination);
    ASSERT_FALSE(none.has_value());
    EXPECT_EQ(none.error().code, "log.bad_options");

    AsyncSinkOptions no_queue;
    no_queue.queue_lines = 0;
    auto zero = ms::log::make_async_sink(no_queue);
    ASSERT_FALSE(zero.has_value());
    EXPECT_EQ(zero.error().code, "log.bad_options");
}

TEST(AsyncSink, ReportsAFileThatCannotBeOpened) {
    const auto dir = test_dir();
    std::ofstream(dir / "not_a_dir") << "x";
    auto sink = ms::log::make_async_sink({.to_stderr = false, .file = dir / "not_a_dir" / "x.log"});
    ASSERT_FALSE(sink.has_value());
    EXPECT_EQ(sink.error().code, "log.sink_failed");
}

TEST(MemorySink, KeepsLinesInOrder) {
    ms::log::MemorySink sink;
    sink.write(Level::Info, "a");
    sink.write(Level::Error, "b");
    EXPECT_EQ(sink.lines(), (std::vector<std::string>{"a", "b"}));
    EXPECT_EQ(sink.text(), "a\nb\n");
    sink.clear();
    EXPECT_TRUE(sink.lines().empty());
}

}  // namespace
