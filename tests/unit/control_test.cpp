#include "opensm/core/cycle.hpp"
#include "opensm/core/functional.hpp"

#include <gtest/gtest.h>

#include <array>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using opensm::CycleEventKind;
using opensm::CycleOptions;
using opensm::LaneState;
using opensm::run_sm;
using opensm::WarpState;
using opensm::isa::assemble;

TEST(SimtControl, NestedPathsRestoreTheirMasksAtASharedJoin) {
    const auto program =
        assemble("LANEID r1\nMOVI r2, 2\nAND r3, r1, r2\nCMP p0, r3, r2\nBR p0, outer, done\n"
                 "MOVI r0, 10\nBRA done\n"
                 "outer: MOVI r2, 1\nAND r3, r1, r2\nCMP p1, r3, r2\nBR p1, high, done\n"
                 "MOVI r0, 20\nBRA done\nhigh: MOVI r0, 30\n"
                 "done: ADD r0, r0, r2\nHALT");
    std::array warps{WarpState{std::vector<LaneState>(4), {}}};
    CycleOptions options;
    options.trace = true;
    const auto result = run_sm(program, warps, options);
    using MaskAtPc = std::pair<std::size_t, std::uint32_t>;
    std::vector<MaskAtPc> issued;
    for (const auto &event : result.events) {
        if (event.kind == CycleEventKind::issue) {
            issued.emplace_back(event.pc, event.partial_mask);
        }
    }
    EXPECT_EQ(issued, (std::vector<MaskAtPc>{{0, 0},
                                             {1, 0},
                                             {2, 0},
                                             {3, 0},
                                             {4, 0},
                                             {7, 12},
                                             {8, 12},
                                             {9, 12},
                                             {10, 12},
                                             {13, 8},
                                             {11, 4},
                                             {12, 4},
                                             {5, 3},
                                             {6, 3},
                                             {14, 0},
                                             {15, 0}}));
    const std::array expected{12u, 12u, 21u, 31u};
    for (std::size_t lane = 0; lane < expected.size(); ++lane) {
        EXPECT_EQ(warps[0].lanes[lane].registers[0], expected[lane]);
        EXPECT_EQ(warps[0].lanes[lane].predicates[1], lane == 3);
    }
    EXPECT_EQ(result.execution.active_lane_instructions, 43u);
    EXPECT_EQ(result.execution.lane_instruction_slots, 64u);
    EXPECT_TRUE(warps[0].halted);
}

TEST(SimtControl, EmptyTakenPathAndLaneIdInTheReference) {
    const auto program = assemble("LANEID r1\nCMP p0, r1, r0\n"
                                  "BR p0, join, join\nMOVI r0, 9\njoin: HALT");
    std::array warps{WarpState{std::vector<LaneState>(3), {}}};
    const auto result = run_sm(program, warps);
    EXPECT_EQ(result.retired, 5u);
    EXPECT_EQ(warps[0].lanes[0].registers[0], 0u);
    EXPECT_EQ(warps[0].lanes[1].registers[0], 9u);
    EXPECT_EQ(warps[0].lanes[2].registers[0], 9u);
    WarpState reference{std::vector<LaneState>(3), {}};
    opensm::run_functional(assemble("LANEID r1\nHALT"), reference);
    EXPECT_EQ(reference.lanes[2].registers[1], 2u);
}

TEST(SimtControl, InvalidTargetsAndPartialWarpBarriersFault) {
    EXPECT_THROW(static_cast<void>(assemble("here: BR p0, here, end\nend: HALT")),
                 std::runtime_error);
    EXPECT_THROW(static_cast<void>(assemble("BR p0, yes, missing\nyes: HALT")), std::runtime_error);
    for (const auto body : {"BAR", "HALT", "BRA start"}) {
        SCOPED_TRACE(body);
        const auto program = assemble(std::string{"start: BR p0, taken, join\nBRA join\n"} +
                                      "taken: " + body + "\njoin: HALT");
        std::array warps{WarpState{std::vector<LaneState>(2), {}}};
        warps[0].lanes[1].predicates[0] = true;
        EXPECT_THROW(static_cast<void>(run_sm(program, warps)), std::runtime_error);
        EXPECT_EQ(warps[0].instructions_executed, 1u);
    }
}

TEST(BlockBarrier, ReleasesEachGenerationBeforeNewIssueInTheSameCycle) {
    std::array warps{WarpState{std::vector<LaneState>(1), {}},
                     WarpState{std::vector<LaneState>(1), {}}};
    CycleOptions options;
    options.trace = true;
    const auto result = run_sm(assemble("BAR\nBAR\nHALT"), warps, options);
    EXPECT_EQ(result.barrier_releases, 2u);
    EXPECT_EQ(result.scheduler_stalls.barrier, 2u);
    EXPECT_EQ(result.cycles, 7u);
    ASSERT_EQ(result.events.size(), 12u);
    EXPECT_EQ(result.events[3], (opensm::CycleEvent{2, 0, CycleEventKind::retire, 1}));
    EXPECT_EQ(result.events[4], (opensm::CycleEvent{2, 1, CycleEventKind::issue, 0}));
}

TEST(BlockBarrier, DiagnosesMissingParticipantsAndMismatchedStaticBarriers) {
    for (const auto source :
         {"BR p0, other\nBAR\nHALT\nother: HALT", "BR p0, other\nBAR\nHALT\nother: BAR\nHALT"}) {
        auto program = assemble(source);
        std::array warps{WarpState{std::vector<LaneState>(1), {}},
                         WarpState{std::vector<LaneState>(1), {}}};
        warps[1].lanes[0].predicates[0] = true;
        try {
            static_cast<void>(run_sm(program, warps));
            FAIL() << "expected barrier deadlock";
        } catch (const std::runtime_error &error) {
            EXPECT_TRUE(std::string_view{error.what()}.starts_with("block barrier deadlock:"));
        }
    }
}

} // namespace
