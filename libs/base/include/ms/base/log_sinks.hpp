#pragma once

// Sinks for ms::log. spdlog is used only behind make_async_sink(), in log_sinks.cpp;
// nothing else includes it (checked by tools/check_invariants.cmake), so every line
// goes through the logger's redaction.

#include "ms/base/error.hpp"
#include "ms/base/log.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace ms::log {

// Keeps lines in memory. For tests: assert on what was logged, and that no secret was.
class MemorySink final : public Sink {
public:
    void write(Level level, std::string_view line) noexcept override;
    void flush() noexcept override {}

    [[nodiscard]] std::vector<std::string> lines() const;
    // All lines, each followed by '\n'.
    [[nodiscard]] std::string text() const;
    void clear();

private:
    mutable std::mutex mutex_;
    std::vector<std::string> lines_;
};

struct AsyncSinkOptions {
    // Also write to standard error. The desktop app reads msd's stderr.
    bool to_stderr = true;
    // Write to this file, rotated by size: file, file.1, ..., file.<max_files>.
    // Empty: no file.
    std::filesystem::path file;
    std::size_t max_file_bytes = std::size_t{10} * 1024 * 1024;
    std::size_t max_files = 5;
    // Lines waiting for the writer thread. When it is full the oldest line is dropped and
    // counted, rather than the caller waiting (CLAUDE.md invariant 4).
    std::size_t queue_lines = 8192;
};

// A sink that hands lines to a background thread. Destroying it writes out what is queued.
class AsyncSink : public Sink {
public:
    // Lines dropped because the queue was full.
    [[nodiscard]] virtual std::uint64_t dropped() const noexcept = 0;
    // Lines lost to write errors (disk full, file removed). Never fatal.
    [[nodiscard]] virtual std::uint64_t write_errors() const noexcept = 0;
};

// Error codes: "log.bad_options", "log.sink_failed" (for example, the file can't be opened).
[[nodiscard]] Result<std::shared_ptr<AsyncSink>> make_async_sink(const AsyncSinkOptions& options);

}  // namespace ms::log
