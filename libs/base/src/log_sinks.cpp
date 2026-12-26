// The only file that uses spdlog (checked by tools/check_invariants.cmake).

#include "ms/base/log_sinks.hpp"

#include <spdlog/async.h>
#include <spdlog/async_logger.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_sinks.h>

#include <atomic>
#include <exception>
#include <type_traits>
#include <utility>

namespace ms::log {

void MemorySink::write(Level /*level*/, std::string_view line) noexcept {
    try {
        const std::scoped_lock lock(mutex_);
        lines_.emplace_back(line);
    } catch (...) {  // NOLINT(bugprone-empty-catch): out of memory in a test sink
    }
}

std::vector<std::string> MemorySink::lines() const {
    const std::scoped_lock lock(mutex_);
    return lines_;
}

std::string MemorySink::text() const {
    const std::scoped_lock lock(mutex_);
    std::string out;
    for (const auto& line : lines_) {
        out.append(line).append("\n");
    }
    return out;
}

void MemorySink::clear() {
    const std::scoped_lock lock(mutex_);
    lines_.clear();
}

namespace {

constexpr spdlog::level::level_enum to_spdlog(Level level) noexcept {
    switch (level) {
        case Level::Trace:
            return spdlog::level::trace;
        case Level::Debug:
            return spdlog::level::debug;
        case Level::Info:
            return spdlog::level::info;
        case Level::Warn:
            return spdlog::level::warn;
        case Level::Error:
            return spdlog::level::err;
        case Level::Critical:
            return spdlog::level::critical;
        case Level::Off:
            break;
    }
    return spdlog::level::off;
}

spdlog::filename_t to_filename(const std::filesystem::path& path) {
    // Windows builds set SPDLOG_WCHAR_FILENAMES (cmake/triplets/x64-windows-ms.cmake), so
    // non-ASCII paths survive. Elsewhere file names are bytes, UTF-8 by convention.
#ifdef SPDLOG_WCHAR_FILENAMES
    return path.wstring();
#else
    return path.string();
#endif
}

class SpdlogAsyncSink final : public AsyncSink {
public:
    SpdlogAsyncSink(std::size_t queue_lines, std::vector<spdlog::sink_ptr> sinks)
        : pool_(std::make_shared<spdlog::details::thread_pool>(queue_lines, 1)),
          logger_(std::make_shared<spdlog::async_logger>(
              "ms", sinks.begin(), sinks.end(), pool_,
              spdlog::async_overflow_policy::overrun_oldest)) {
        logger_->set_pattern("%v");                // our lines are complete JSON objects
        logger_->set_level(spdlog::level::trace);  // the Logger filters, not spdlog
        logger_->flush_on(spdlog::level::err);
        // Called on the writer thread. Write errors are counted, never printed or thrown:
        // a full disk must not affect the stream (CLAUDE.md invariant 14).
        logger_->set_error_handler([errors = errors_](const std::string& /*message*/) {
            errors->fetch_add(1, std::memory_order_relaxed);
        });
    }

    SpdlogAsyncSink(const SpdlogAsyncSink&) = delete;
    SpdlogAsyncSink& operator=(const SpdlogAsyncSink&) = delete;
    SpdlogAsyncSink(SpdlogAsyncSink&&) = delete;
    SpdlogAsyncSink& operator=(SpdlogAsyncSink&&) = delete;

    ~SpdlogAsyncSink() override {
        flush();
        // Members go in reverse order: the logger, then the pool, whose destructor lets
        // the writer thread finish the queue and joins it.
    }

    void write(Level level, std::string_view line) noexcept override {
        try {
            logger_->log(to_spdlog(level), spdlog::string_view_t(line.data(), line.size()));
        } catch (...) {
            errors_->fetch_add(1, std::memory_order_relaxed);
        }
    }

    void flush() noexcept override {
        try {
            logger_->flush();
        } catch (...) {
            errors_->fetch_add(1, std::memory_order_relaxed);
        }
    }

    [[nodiscard]] std::uint64_t dropped() const noexcept override {
        return pool_->overrun_counter();
    }

    [[nodiscard]] std::uint64_t write_errors() const noexcept override {
        return errors_->load(std::memory_order_relaxed);
    }

private:
    // Shared with the error handler, which may run on the writer thread until the pool
    // is gone.
    std::shared_ptr<std::atomic<std::uint64_t>> errors_ =
        std::make_shared<std::atomic<std::uint64_t>>(0);
    std::shared_ptr<spdlog::details::thread_pool> pool_;
    std::shared_ptr<spdlog::async_logger> logger_;
};

}  // namespace

Result<std::shared_ptr<AsyncSink>> make_async_sink(const AsyncSinkOptions& options) {
    if (options.queue_lines == 0 || options.max_file_bytes == 0) {
        return fail("log.bad_options", "queue_lines and max_file_bytes must be positive");
    }
    if (!options.to_stderr && options.file.empty()) {
        return fail("log.bad_options", "no destination: set to_stderr or file");
    }
    try {
        std::vector<spdlog::sink_ptr> sinks;
        if (options.to_stderr) {
            sinks.push_back(std::make_shared<spdlog::sinks::stderr_sink_mt>());
        }
        if (!options.file.empty()) {
            sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                to_filename(options.file), options.max_file_bytes, options.max_files));
        }
        return std::make_shared<SpdlogAsyncSink>(options.queue_lines, std::move(sinks));
    } catch (const std::exception& e) {
        return fail("log.sink_failed", e.what());
    }
}

}  // namespace ms::log
