#include "opensm/scheduler/warp_scheduler.hpp"

#include <gtest/gtest.h>

#include <array>
#include <optional>

namespace {

using opensm::SchedulerPolicy;
using opensm::WarpReadiness;
using opensm::WarpScheduler;

constexpr auto ready = WarpReadiness::ready;
constexpr auto raw = WarpReadiness::raw;
constexpr auto busy = WarpReadiness::structural;
constexpr auto halted = WarpReadiness::halted;

TEST(WarpScheduler, RoundRobinSkipsBlockedWarpsAndKeepsItsCursorOnIdleCycles) {
    WarpScheduler scheduler{SchedulerPolicy::round_robin};
    EXPECT_EQ(scheduler.select(std::array{ready, ready, halted}), 0u);
    EXPECT_EQ(scheduler.select(std::array{ready, ready, halted}), 1u);
    EXPECT_EQ(scheduler.select(std::array{raw, busy, halted}), std::nullopt);
    EXPECT_EQ(scheduler.select(std::array{ready, ready, halted}), 0u);
    EXPECT_EQ(scheduler.select(std::array{ready, busy, ready}), 2u);
}

TEST(WarpScheduler, GreedyRetainsItsWarpWhileOldestReadyReturnsToTheOldest) {
    WarpScheduler greedy{SchedulerPolicy::greedy_then_oldest};
    WarpScheduler oldest{SchedulerPolicy::oldest_ready};
    const std::array all_ready{ready, ready, ready};
    for (auto *scheduler : {&greedy, &oldest}) {
        EXPECT_EQ(scheduler->select(all_ready), 0u);
        EXPECT_EQ(scheduler->select(std::array{raw, ready, ready}), 1u);
    }
    EXPECT_EQ(greedy.select(all_ready), 1u);
    EXPECT_EQ(oldest.select(all_ready), 0u);
}

TEST(WarpScheduler, TwoLevelPromotesReadyPendingWarpsOnDependenciesAndHalt) {
    WarpScheduler scheduler{SchedulerPolicy::two_level};
    EXPECT_EQ(scheduler.select(std::array{ready, ready, ready}), 0u);
    EXPECT_EQ(scheduler.select(std::array{ready, ready, ready}), 1u);
    EXPECT_EQ(scheduler.select(std::array{raw, busy, ready}), 2u);
    EXPECT_EQ(scheduler.select(std::array{ready, busy, ready}), 2u);
    EXPECT_EQ(scheduler.select(std::array{ready, halted, raw}), 0u);

    WarpScheduler structural_only{SchedulerPolicy::two_level};
    EXPECT_EQ(structural_only.select(std::array{busy, busy, ready}), std::nullopt);
    EXPECT_EQ(structural_only.select(std::array{ready, busy, ready}), 0u);
}

TEST(WarpScheduler, AdaptivePrefersComputeUnderPressureWithBoundedDeferral) {
    WarpScheduler scheduler{SchedulerPolicy::adaptive_memory_aware};
    opensm::MemoryPressure pressure;
    pressure.global_candidates.set(0);
    pressure.busy = true;
    const std::array both{ready, ready};
    for (std::uint8_t cycle = 0; cycle < opensm::adaptive_deferral_limit; ++cycle) {
        EXPECT_EQ(scheduler.select(both, pressure), 1u);
    }
    EXPECT_EQ(scheduler.select(both, pressure), 0u);
    EXPECT_EQ(scheduler.select(std::array{ready, raw}, pressure), 0u);
    EXPECT_EQ(scheduler.select(std::array{busy, raw}, pressure), std::nullopt);
}

TEST(WarpScheduler, AdaptiveUsesRoundRobinWithoutPressure) {
    WarpScheduler scheduler{SchedulerPolicy::adaptive_memory_aware};
    opensm::MemoryPressure pressure;
    pressure.global_candidates.set(0);
    const std::array both{ready, ready};
    EXPECT_EQ(scheduler.select(both, pressure), 0u);
    EXPECT_EQ(scheduler.select(both, pressure), 1u);
}

} // namespace
