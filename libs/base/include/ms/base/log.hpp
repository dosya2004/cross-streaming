#pragma once

// Structured logging: one JSON object per line (docs/ARCHITECTURE.md, Observability).
//
//   logger.info("ingest.port_in_use", {{"port", 1935}, {"fallback", 1936}});
//
//   {"ts":"2026-01-01T00:00:00.000Z","lvl":"info","comp":"ingest",
//    "ev":"ingest.port_in_use","port":1935,"fallback":1936}
//
// Rules:
// - An event is a stable, dot-separated name, not prose. Alerts, dashboards and the
//   scenario catalog match on it; renaming one is a breaking change.
// - Tokens, stream keys and passwords go in as Secret; chat text, usernames and e-mail
//   addresses as Personal. Neither is ever printed, at any level (CLAUDE.md invariant 11).
//   Every string value is also scrubbed by the Redactor (redact.hpp).
// - Logging never throws and never blocks: the line is handed to a Sink, which must
//   queue it (CLAUDE.md invariants 4 and 14).
// - Time comes from the injected Clock (invariant 2), so tests get exact timestamps.
// - Field keys "ts", "lvl", "comp" and "ev" are reserved; a field using one is written
//   with a leading underscore ("_ev").

#include "ms/base/clock.hpp"
#include "ms/base/redact.hpp"

#include <atomic>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

namespace ms::log {

enum class Level : std::uint8_t { Trace, Debug, Info, Warn, Error, Critical, Off };

// "trace", "debug", "info", "warn", "error", "critical", "off".
[[nodiscard]] std::string_view to_string(Level level) noexcept;
[[nodiscard]] std::optional<Level> parse_level(std::string_view text) noexcept;

// A token, stream key, password or signature. Printed as "[secret]".
struct Secret {
    std::string_view value;
};

// Chat text, a username, an e-mail address. Printed as "[personal]".
struct Personal {
    std::string_view value;
};

namespace detail {
// Character types: a lone char is almost always a mistake, so it does not compile.
// signed char and unsigned char (int8_t, uint8_t) are numbers.
template <class T>
concept CharLike =
    std::same_as<std::remove_cv_t<T>, char> || std::same_as<std::remove_cv_t<T>, wchar_t> ||
    std::same_as<std::remove_cv_t<T>, char8_t> || std::same_as<std::remove_cv_t<T>, char16_t> ||
    std::same_as<std::remove_cv_t<T>, char32_t>;
}  // namespace detail

// One key/value pair of a log line. Holds views: it only lives for the call that logs it.
class Field {
public:
    using Value =
        std::variant<std::string_view, std::int64_t, std::uint64_t, double, bool, Secret, Personal>;

    Field(std::string_view key, std::string_view value) noexcept : key_(key), value_(value) {}
    Field(std::string_view key, const std::string& value) noexcept
        : key_(key), value_(std::string_view(value)) {}
    Field(std::string_view key, const char* value) noexcept
        : key_(key),
          value_(value != nullptr ? std::string_view(value) : std::string_view("(null)")) {}
    Field(std::string_view key, bool value) noexcept : key_(key), value_(value) {}
    Field(std::string_view key, Secret value) noexcept : key_(key), value_(value) {}
    Field(std::string_view key, Personal value) noexcept : key_(key), value_(value) {}

    template <std::signed_integral T>
        requires(!std::same_as<T, bool> && !detail::CharLike<T>)
    Field(std::string_view key, T value) noexcept
        : key_(key), value_(static_cast<std::int64_t>(value)) {}

    template <std::unsigned_integral T>
        requires(!std::same_as<T, bool> && !detail::CharLike<T>)
    Field(std::string_view key, T value) noexcept
        : key_(key), value_(static_cast<std::uint64_t>(value)) {}

    template <std::floating_point T>
    Field(std::string_view key, T value) noexcept : key_(key), value_(static_cast<double>(value)) {}

    // Without these, a char or a pointer would silently become a bool.
    template <detail::CharLike T>
    Field(std::string_view key, T value) = delete;
    template <class T>
        requires(!detail::CharLike<T>)
    Field(std::string_view key, const T* value) = delete;

    [[nodiscard]] std::string_view key() const noexcept { return key_; }
    [[nodiscard]] const Value& value() const noexcept { return value_; }

private:
    std::string_view key_;
    Value value_;
};

// Where finished lines go. Implementations: MemorySink and the async file/stderr sink
// in log_sinks.hpp.
class Sink {
public:
    Sink() = default;
    Sink(const Sink&) = delete;
    Sink& operator=(const Sink&) = delete;
    Sink(Sink&&) = delete;
    Sink& operator=(Sink&&) = delete;
    virtual ~Sink() = default;

    // One complete line, without the newline. Called from any thread, including Asio
    // strands: must not block and must not throw.
    virtual void write(Level level, std::string_view line) noexcept = 0;

    // Asks for buffered lines to be written out. May return before they are.
    virtual void flush() noexcept = 0;
};

// What all loggers of a process share: the sink, the clock, the redactor and the level.
class LogCore {
public:
    // A null sink or clock is replaced by a sink that drops everything or the system clock.
    LogCore(std::shared_ptr<Sink> sink, std::shared_ptr<const Clock> clock,
            Level level = Level::Info);

    void set_level(Level level) noexcept { level_.store(level, std::memory_order_relaxed); }
    [[nodiscard]] Level level() const noexcept { return level_.load(std::memory_order_relaxed); }

    [[nodiscard]] Redactor& redactor() noexcept { return redactor_; }
    [[nodiscard]] const Redactor& redactor() const noexcept { return redactor_; }
    [[nodiscard]] Sink& sink() const noexcept { return *sink_; }
    [[nodiscard]] const Clock& clock() const noexcept { return *clock_; }

private:
    std::shared_ptr<Sink> sink_;
    std::shared_ptr<const Clock> clock_;
    Redactor redactor_;
    std::atomic<Level> level_;
};

// A cheap, copyable handle that components keep. Thread-safe.
class Logger {
public:
    // Discards everything, so a component built without a logger still works.
    Logger() = default;
    Logger(std::shared_ptr<LogCore> core, std::string_view component);

    // A logger for a part of this component: "ingest" -> "ingest.rtmp".
    [[nodiscard]] Logger child(std::string_view name) const;

    // A logger that adds these fields to every line, for correlation
    // ({"session", id}, {"platform", "kick"}). The values are redacted and copied now.
    [[nodiscard]] Logger with(std::initializer_list<Field> fields) const;

    [[nodiscard]] bool enabled(Level level) const noexcept;
    [[nodiscard]] std::string_view component() const noexcept { return component_; }

    void log(Level level, std::string_view event,
             std::initializer_list<Field> fields = {}) const noexcept;

    void trace(std::string_view event, std::initializer_list<Field> fields = {}) const noexcept {
        log(Level::Trace, event, fields);
    }
    void debug(std::string_view event, std::initializer_list<Field> fields = {}) const noexcept {
        log(Level::Debug, event, fields);
    }
    void info(std::string_view event, std::initializer_list<Field> fields = {}) const noexcept {
        log(Level::Info, event, fields);
    }
    void warn(std::string_view event, std::initializer_list<Field> fields = {}) const noexcept {
        log(Level::Warn, event, fields);
    }
    void error(std::string_view event, std::initializer_list<Field> fields = {}) const noexcept {
        log(Level::Error, event, fields);
    }
    void critical(std::string_view event, std::initializer_list<Field> fields = {}) const noexcept {
        log(Level::Critical, event, fields);
    }

private:
    std::shared_ptr<LogCore> core_;
    std::string component_;
    std::string context_;  // rendered ,"key":value pairs from with()
};

}  // namespace ms::log
