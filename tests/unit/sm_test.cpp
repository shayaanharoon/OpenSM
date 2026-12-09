#include "opensm/core/cycle.hpp"
#include "opensm/core/functional.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace {

using opensm::CycleEvent;
using opensm::CycleEventKind;
using opensm::CycleOptions;
using opensm::LaneState;
using opensm::run_sm;
using opensm::SchedulerPolicy;
using opensm::WarpState;
using opensm::isa::assemble;

constexpr auto issued = CycleEventKind::issue;
constexpr auto retired = CycleEventKind::retire;

TEST(StreamingMultiprocessor, AccountsForRawAndStructuralStallsAcrossTwoWarps) {
    const auto program = assemble("MUL r1, r0, r0\nADD r0, r1, r1\nHALT");
    std::array warps{WarpState{std::vector<LaneState>(1), {}},
                     WarpState{std::vector<LaneState>(1), {}}};
    warps[0].lanes[0].registers[0] = 3;
    warps[1].lanes[0].registers[0] = 4;
    CycleOptions options;
    options.trace = true;
    const auto result = run_sm(program, warps, options);

    EXPECT_EQ(result.cycles, 9u);
    EXPECT_EQ(result.issued, 6u);
    EXPECT_EQ(result.retired, 6u);
    EXPECT_EQ(result.scheduler_stalls, (opensm::SchedulerStalls{4, 0, 0, 2, 2}));
    EXPECT_EQ(result.events, (std::vector<CycleEvent>{{0, 0, issued, 0},
                                                      {3, 0, retired, 0},
                                                      {3, 0, issued, 1},
                                                      {4, 1, issued, 0},
                                                      {5, 1, retired, 0},
                                                      {5, 2, issued, 0},
                                                      {6, 0, retired, 1},
                                                      {6, 2, retired, 0},
                                                      {6, 1, issued, 1},
                                                      {7, 1, retired, 1},
                                                      {7, 2, issued, 1},
                                                      {8, 2, retired, 1}}));
    EXPECT_EQ(warps[0].lanes[0].registers[0], 18u);
    EXPECT_EQ(warps[1].lanes[0].registers[0], 32u);
}

TEST(StreamingMultiprocessor, WawBlocksAYoungerWriterOnAFreeUnit) {
    const auto program = assemble("MUL r1, r2, r3\nMOVI r1, 99\nHALT");
    std::array warps{WarpState{std::vector<LaneState>(1), {}}};
    CycleOptions options;
    options.trace = true;
    const auto result = run_sm(program, warps, options);

    ASSERT_GE(result.events.size(), 3u);
    EXPECT_EQ(result.events[2], (CycleEvent{3, 1, issued, 0}));
    EXPECT_EQ(result.cycles, 6u);
    EXPECT_EQ(result.scheduler_stalls, (opensm::SchedulerStalls{0, 2, 0, 0, 2}));
    EXPECT_EQ(warps[0].lanes[0].registers[1], 99u);
}

TEST(StreamingMultiprocessor, CapturesOperandsAtIssueAndRetiresEachWarpInOrder) {
    const auto program = assemble("MUL r1, r2, r3\nMOVI r2, 99\nMOVI r4, 1\nHALT");
    std::array initial{WarpState{std::vector<LaneState>(1), {}}};
    initial[0].lanes[0].registers[2] = 6;
    initial[0].lanes[0].registers[3] = 7;
    auto warps = initial;
    CycleOptions options;
    options.trace = true;
    const auto result = run_sm(program, warps, options);

    EXPECT_EQ(result.cycles, 5u);
    EXPECT_EQ(result.scheduler_stalls, opensm::SchedulerStalls{});
    EXPECT_EQ(result.events, (std::vector<CycleEvent>{{0, 0, issued, 0},
                                                      {1, 1, issued, 0},
                                                      {2, 2, issued, 0},
                                                      {3, 0, retired, 0},
                                                      {3, 1, retired, 0},
                                                      {3, 2, retired, 0},
                                                      {3, 3, issued, 0},
                                                      {4, 3, retired, 0}}));
    EXPECT_EQ(warps[0].lanes[0].registers[1], 42u);
    EXPECT_EQ(warps[0].lanes[0].registers[2], 99u);

    options.cycle_limit = 3;
    warps = initial;
    EXPECT_THROW(static_cast<void>(run_sm(program, warps, options)), std::runtime_error);
    EXPECT_EQ(warps, initial);
}

TEST(StreamingMultiprocessor, ScoreboardsPredicatesAndWaitsForResolvedControl) {
    const auto program = assemble("CMP p0, r0, r0\nBR p0, end\nMOVI r0, 99\nend: HALT");
    std::array warps{WarpState{std::vector<LaneState>(2), {}}};
    CycleOptions options;
    options.latency.alu = 3;
    options.latency.control = 2;
    options.trace = true;
    const auto result = run_sm(program, warps, options);

    EXPECT_EQ(result.cycles, 8u);
    EXPECT_EQ(result.scheduler_stalls, (opensm::SchedulerStalls{2, 0, 2, 0, 4}));
    EXPECT_EQ(result.events, (std::vector<CycleEvent>{{0, 0, issued, 0},
                                                      {3, 0, retired, 0},
                                                      {3, 1, issued, 0},
                                                      {5, 1, retired, 0},
                                                      {5, 3, issued, 0},
                                                      {7, 3, retired, 0}}));
    EXPECT_EQ(warps[0].lanes[0].registers[0], 0u);
}

TEST(StreamingMultiprocessor, EachPolicyMatchesTheReferenceAndRepeatsItsTrace) {
    const auto program = assemble("MUL r0, r1, r2\nSHR r3, r1, r2\nADD r0, r0, r3\n"
                                  "CMP p0, r2, r3\nBR p0, done\nXOR r0, r0, r2\ndone: HALT");
    const std::array policies{SchedulerPolicy::round_robin, SchedulerPolicy::greedy_then_oldest,
                              SchedulerPolicy::oldest_ready, SchedulerPolicy::two_level};
    std::vector<WarpState> initial(4);
    for (std::size_t id = 0; id < initial.size(); ++id) {
        auto &warp = initial[id];
        warp.lanes.resize(2);
        warp.global_memory = {0x12, 0x34};
        for (std::size_t lane = 0; lane < warp.lanes.size(); ++lane) {
            warp.lanes[lane].registers[1] = 0xffffffffu - static_cast<std::uint32_t>(id + lane);
            warp.lanes[lane].registers[2] = 5;
        }
    }
    auto expected = initial;
    for (auto &warp : expected) {
        opensm::run_functional(program, warp);
    }

    for (const auto policy : policies) {
        SCOPED_TRACE(static_cast<int>(policy));
        auto first = initial;
        auto repeat = initial;
        CycleOptions options;
        options.trace = true;
        options.scheduler = policy;
        const auto result = run_sm(program, first, options);
        EXPECT_EQ(result, run_sm(program, repeat, options));
        EXPECT_EQ(first, expected);
        EXPECT_EQ(repeat, expected);
        EXPECT_EQ(result.issued, result.retired);
        EXPECT_EQ(result.events.size(), result.retired * 2u);

        auto untraced = initial;
        options.trace = false;
        auto counters = result;
        counters.events.clear();
        EXPECT_EQ(counters, run_sm(program, untraced, options));
        EXPECT_EQ(untraced, expected);
    }
}

TEST(StreamingMultiprocessor, RejectsInvalidLaunchesAndFaultsAfterOlderWorkRetires) {
    const auto program = assemble("MUL r0, r1, r2\nLOAD r1, [r0]");
    std::array warps{WarpState{std::vector<LaneState>(1), {}}};
    warps[0].lanes[0].registers[1] = 6;
    warps[0].lanes[0].registers[2] = 7;
    EXPECT_THROW(static_cast<void>(run_sm(program, warps)), std::runtime_error);
    EXPECT_EQ(warps[0].pc, 1u);
    EXPECT_EQ(warps[0].instructions_executed, 1u);
    EXPECT_EQ(warps[0].lanes[0].registers[0], 42u);

    EXPECT_THROW(static_cast<void>(run_sm(program, std::span<WarpState>{})), std::invalid_argument);
    std::vector<WarpState> too_many(opensm::max_resident_warps + 1u);
    EXPECT_THROW(static_cast<void>(run_sm(program, too_many)), std::invalid_argument);
}

} // namespace
