#include "ms/base/clock.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

TEST(FakeClock, StandsStillUntilAdvanced) {
    ms::FakeClock clock;
    const auto mono = clock.now();
    const auto wall = clock.wall_now();
    EXPECT_EQ(clock.now(), mono);
    EXPECT_EQ(clock.wall_now(), wall);
}

TEST(FakeClock, AdvanceMovesBothClocks) {
    ms::FakeClock clock;
    const auto mono = clock.now();
    const auto wall = clock.wall_now();
    clock.advance(1500ms);
    EXPECT_EQ(clock.now() - mono, 1500ms);
    EXPECT_EQ(clock.wall_now() - wall, 1500ms);
}

TEST(FakeClock, NeverGoesBackwards) {
    ms::FakeClock clock;
    const auto mono = clock.now();
    clock.advance(-5s);
    EXPECT_EQ(clock.now(), mono);
}

// SCENARIOS MED-12: a wall-clock jump must not affect monotonic time.
TEST(FakeClock, WallJumpLeavesMonotonicTimeAlone) {
    ms::FakeClock clock;
    const auto mono = clock.now();
    const auto wall = clock.wall_now();
    clock.jump_wall(-1h);
    EXPECT_EQ(clock.now(), mono);
    EXPECT_EQ(wall - clock.wall_now(), 1h);
}

// SCENARIOS MED-13: a 30-day stream is simulated instantly and without overflow.
TEST(FakeClock, SimulatesThirtyDaysWithoutOverflow) {
    ms::FakeClock clock;
    const auto start = clock.now();
    constexpr auto kTick = 20ms;  // one 50 fps frame
    const auto ticks =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::days{30}) / kTick;
    for (std::int64_t i = 0; i < ticks; i += 1000) {
        clock.advance(kTick * 1000);
    }
    EXPECT_GE(clock.now() - start, std::chrono::days{30});
}

TEST(FakeClock, StartsAwayFromZero) {
    ms::FakeClock clock;
    EXPECT_GT(clock.now().time_since_epoch(), 24h);
    EXPECT_GT(clock.wall_now().time_since_epoch(), 24h * 365 * 50);
}

TEST(FakeClock, ConcurrentAdvancesAreNotLost) {
    ms::FakeClock clock;
    const auto start = clock.now();
    constexpr int kThreads = 8;
    constexpr int kSteps = 10'000;
    std::vector<std::jthread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&clock] {
            for (int i = 0; i < kSteps; ++i) {
                clock.advance(1us);
            }
        });
    }
    threads.clear();  // joins
    EXPECT_EQ(clock.now() - start, std::chrono::microseconds{kThreads * kSteps});
}

TEST(SystemClock, MonotonicTimeDoesNotGoBackwards) {
    ms::SystemClock clock;
    auto previous = clock.now();
    for (int i = 0; i < 1000; ++i) {
        const auto current = clock.now();
        EXPECT_GE(current, previous);
        previous = current;
    }
}

TEST(SystemClock, UsableThroughTheInterface) {
    ms::SystemClock system;
    const ms::Clock& clock = system;
    const auto before = clock.now();
    std::this_thread::sleep_for(1ms);
    EXPECT_GT(clock.now(), before);
}

}  // namespace
