#include "ms/base/log.hpp"

#include "ms/base/json_escape.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <iterator>
#include <utility>

namespace ms::log {

namespace {

constexpr std::array<std::string_view, 7> kLevelNames = {
    "trace", "debug", "info", "warn", "error", "critical", "off",
};

constexpr std::array<std::string_view, 4> kReservedKeys = {"ts", "lvl", "comp", "ev"};

// A string value longer than this is cut, so one bad message can't flood the log.
constexpr std::size_t kMaxValueBytes = 4096;

constexpr std::string_view kPersonalMarker = "[personal]";

class NullSink final : public Sink {
public:
    void write(Level /*level*/, std::string_view /*line*/) noexcept override {}
    void flush() noexcept override {}
};

// 2026-01-01T00:00:00.000Z
void append_timestamp(std::string& out, Clock::WallTime time) {
    using namespace std::chrono;
    const auto ms_time = floor<milliseconds>(time);
    const auto day = floor<days>(ms_time);
    const year_month_day date{day};
    const hh_mm_ss clock_time{ms_time - day};
    std::format_to(std::back_inserter(out), "{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}Z",
                   static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                   static_cast<unsigned>(date.day()), clock_time.hours().count(),
                   clock_time.minutes().count(), clock_time.seconds().count(),
                   clock_time.subseconds().count());
}

void append_quoted(std::string& out, std::string_view text) {
    out += '"';
    json::append_escaped(out, text);
    out += '"';
}

// Cuts at a UTF-8 character boundary and says how much was dropped.
void truncate(std::string& text) {
    if (text.size() <= kMaxValueBytes) {
        return;
    }
    auto cut = kMaxValueBytes;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) {
        --cut;
    }
    const auto dropped = text.size() - cut;
    text.resize(cut);
    std::format_to(std::back_inserter(text), "...[+{} bytes]", dropped);
}

void append_field(std::string& out, const Field& field, const Redactor& redactor) {
    const auto key = field.key();
    out += ",\"";
    if (std::ranges::find(kReservedKeys, key) != kReservedKeys.end()) {
        out += '_';
    }
    json::append_escaped(out, key);
    out += "\":";

    const bool sensitive_key = Redactor::is_sensitive_key(key);
    std::visit(
        [&](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Personal>) {
                append_quoted(out, kPersonalMarker);
            } else {
                // Every branch below is either discarded at compile time or reachable, so
                // compilers see no unreachable code (MSVC C4702).
                const bool secret = std::is_same_v<T, Secret> || sensitive_key;
                if (secret) {
                    append_quoted(out, Redactor::kSecretMarker);
                } else if constexpr (std::is_same_v<T, std::string_view>) {
                    auto clean = redactor.scrub(value);
                    truncate(clean);
                    append_quoted(out, clean);
                } else if constexpr (std::is_same_v<T, bool>) {
                    out += value ? "true" : "false";
                } else if constexpr (std::is_same_v<T, double>) {
                    if (std::isfinite(value)) {
                        std::format_to(std::back_inserter(out), "{}", value);
                    } else {
                        out += "null";  // JSON has no NaN or infinity
                    }
                } else if constexpr (std::is_integral_v<T>) {
                    std::format_to(std::back_inserter(out), "{}", value);
                }
            }
        },
        field.value());
}

}  // namespace

std::string_view to_string(Level level) noexcept {
    const auto index = static_cast<std::size_t>(level);
    return index < kLevelNames.size() ? kLevelNames.at(index) : std::string_view("unknown");
}

std::optional<Level> parse_level(std::string_view text) noexcept {
    for (std::size_t i = 0; i < kLevelNames.size(); ++i) {
        if (kLevelNames.at(i) == text) {
            return static_cast<Level>(i);
        }
    }
    if (text == "warning") {
        return Level::Warn;
    }
    return std::nullopt;
}

LogCore::LogCore(std::shared_ptr<Sink> sink, std::shared_ptr<const Clock> clock, Level level)
    : sink_(sink ? std::move(sink) : std::make_shared<NullSink>()),
      clock_(clock ? std::move(clock) : std::make_shared<SystemClock>()),
      level_(level) {}

Logger::Logger(std::shared_ptr<LogCore> core, std::string_view component)
    : core_(std::move(core)), component_(component) {}

Logger Logger::child(std::string_view name) const {
    Logger copy = *this;
    if (copy.component_.empty()) {
        copy.component_ = name;
    } else {
        copy.component_.append(".").append(name);
    }
    return copy;
}

Logger Logger::with(std::initializer_list<Field> fields) const {
    Logger copy = *this;
    if (core_) {
        for (const auto& field : fields) {
            append_field(copy.context_, field, core_->redactor());
        }
    }
    return copy;
}

bool Logger::enabled(Level level) const noexcept {
    return core_ != nullptr && level != Level::Off && level >= core_->level();
}

void Logger::log(Level level, std::string_view event,
                 std::initializer_list<Field> fields) const noexcept {
    if (!enabled(level)) {
        return;
    }
    try {
        std::string line;
        line.reserve(160 + context_.size());
        line += R"({"ts":")";
        append_timestamp(line, core_->clock().wall_now());
        line += R"(","lvl":")";
        line += to_string(level);
        line += R"(","comp":)";
        append_quoted(line, component_);
        line += R"(,"ev":)";
        append_quoted(line, event);
        line += context_;
        for (const auto& field : fields) {
            append_field(line, field, core_->redactor());
        }
        line += '}';
        // Last net: a registered secret in a key, an event name or a with() value bound
        // before the secret was registered.
        core_->redactor().scrub_registered(line);
        core_->sink().write(level, line);
    } catch (...) {  // NOLINT(bugprone-empty-catch): out of memory; logging must not
                     // take the caller down (CLAUDE.md invariant 14)
    }
}

}  // namespace ms::log
