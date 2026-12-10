// The only file allowed to read the machine's clocks (CLAUDE.md invariant 2;
// checked by tools/check_invariants.cmake).

#include "ms/base/clock.hpp"

#include <algorithm>

namespace ms {

namespace {
using std::chrono::nanoseconds;

// 2026-01-01T00:00:00Z: a realistic wall time for tests.
constexpr nanoseconds::rep kFakeWallStart = 1'767'225'600LL * 1'000'000'000LL;
// About 11.6 days of uptime: a monotonic start that is clearly not zero.
constexpr nanoseconds::rep kFakeMonoStart = 1'000'000LL * 1'000'000'000LL;
}  // namespace

Clock::MonotonicTime SystemClock::now() const {
    return std::chrono::steady_clock::now();
}

Clock::WallTime SystemClock::wall_now() const {
    return std::chrono::system_clock::now();
}

FakeClock::FakeClock() : mono_ns_(kFakeMonoStart), wall_ns_(kFakeWallStart) {}

Clock::MonotonicTime FakeClock::now() const {
    return MonotonicTime(
        std::chrono::duration_cast<MonotonicTime::duration>(nanoseconds(mono_ns_.load())));
}

Clock::WallTime FakeClock::wall_now() const {
    return WallTime(std::chrono::duration_cast<WallTime::duration>(nanoseconds(wall_ns_.load())));
}

void FakeClock::advance(nanoseconds d) {
    const auto step = std::max(d.count(), nanoseconds::rep{0});
    mono_ns_.fetch_add(step);
    wall_ns_.fetch_add(step);
}

void FakeClock::jump_wall(nanoseconds d) {
    wall_ns_.fetch_add(d.count());
}

}  // namespace ms
