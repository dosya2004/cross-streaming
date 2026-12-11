#pragma once

// Injected time (CLAUDE.md invariant 2). Logic never calls `std::chrono::*::now()`;
// it asks a Clock. Production uses SystemClock; tests use FakeClock and move time by
// hand, so hours of stream can be simulated in milliseconds (SCENARIOS MED-11..13).

#include <atomic>
#include <chrono>

namespace ms {

class Clock {
public:
    using MonotonicTime = std::chrono::steady_clock::time_point;
    using WallTime = std::chrono::system_clock::time_point;

    Clock() = default;
    Clock(const Clock&) = delete;
    Clock& operator=(const Clock&) = delete;
    Clock(Clock&&) = delete;
    Clock& operator=(Clock&&) = delete;
    virtual ~Clock() = default;

    // Monotonic time: use it for every timeout, interval, rate and duration.
    [[nodiscard]] virtual MonotonicTime now() const = 0;

    // Wall-clock time, UTC. Only for display and log timestamps; never for timing,
    // because it can jump (NTP, DST, manual change; SCENARIOS MED-12).
    [[nodiscard]] virtual WallTime wall_now() const = 0;
};

// The real clocks of the machine.
class SystemClock final : public Clock {
public:
    [[nodiscard]] MonotonicTime now() const override;
    [[nodiscard]] WallTime wall_now() const override;
};

// A clock that only moves when told to. Thread-safe.
class FakeClock final : public Clock {
public:
    // Starts at an arbitrary fixed point, not at zero, so code that wrongly treats
    // a time_point as "time since start" fails tests.
    FakeClock();

    [[nodiscard]] MonotonicTime now() const override;
    [[nodiscard]] WallTime wall_now() const override;

    // Moves both clocks forward. Negative durations are ignored: time never goes back.
    void advance(std::chrono::nanoseconds d);

    // Moves only the wall clock, in either direction, to simulate NTP or manual
    // changes. The monotonic clock is unaffected, as on a real machine.
    void jump_wall(std::chrono::nanoseconds d);

private:
    std::atomic<std::chrono::nanoseconds::rep> mono_ns_;
    std::atomic<std::chrono::nanoseconds::rep> wall_ns_;
};

}  // namespace ms
