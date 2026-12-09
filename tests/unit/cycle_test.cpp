#include "opensm/core/cycle.hpp"
#include "opensm/core/functional.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

using opensm::CycleEvent;
using opensm::CycleEventKind;
using opensm::CycleOptions;
using opensm::LaneState;
using opensm::run_cycle;
using opensm::WarpState;
using opensm::isa::assemble;

constexpr auto issued = CycleEventKind::issue;
constexpr auto retired = CycleEventKind::retire;

TEST(CycleEngine, AluRetiresBeforeDependentIssueAtConfiguredLatency) {
    const auto program = assemble("MOVI r1, 21\nADD r0, r1, r1\nHALT");
    for (const std::uint32_t latency : {1u, 2u}) {
        SCOPED_TRACE(latency);
        WarpState state{std::vector<LaneState>(2), {}};
        CycleOptions options;
        options.latency.alu = latency;
        options.trace = true;

        const auto result = run_cycle(program, state, options);
        const auto final_issue = 2u * latency;

        EXPECT_EQ(result.cycles, final_issue + 2u);
        EXPECT_EQ(result.issued, 3u);
        EXPECT_EQ(result.retired, 3u);
        EXPECT_EQ(result.in_flight_stalls, 2u * (latency - 1u));
        EXPECT_EQ(result.events, (std::vector<CycleEvent>{{0, 0, issued},
                                                          {latency, 0, retired},
                                                          {latency, 1, issued},
                                                          {final_issue, 1, retired},
                                                          {final_issue, 2, issued},
                                                          {final_issue + 1u, 2, retired}}));
        for (const auto &lane : state.lanes) {
            EXPECT_EQ(lane.registers[0], 42u);
        }
        EXPECT_TRUE(state.halted);
        EXPECT_EQ(state.pc, 2u);
        EXPECT_EQ(state.instructions_executed, 3u);
    }
}

TEST(CycleEngine, ConfigurableMultiplyLatencyBlocksEvenIndependentInstructions) {
    const auto program = assemble("MUL r0, r0, r1\nMOVI r2, 9\nHALT");
    WarpState initial{std::vector<LaneState>(1), {}};
    initial.lanes[0].registers[0] = 6;
    initial.lanes[0].registers[1] = 7;

    for (const std::uint32_t latency : {1u, 3u, 5u}) {
        SCOPED_TRACE(latency);
        auto state = initial;
        CycleOptions options;
        options.latency.multiply = latency;
        options.trace = true;
        const auto result = run_cycle(program, state, options);

        EXPECT_EQ(result.cycles, latency + 3u);
        EXPECT_EQ(result.in_flight_stalls, latency - 1u);
        EXPECT_EQ(result.issued, 3u);
        EXPECT_EQ(result.retired, 3u);
        EXPECT_EQ(result.events, (std::vector<CycleEvent>{{0, 0, issued},
                                                          {latency, 0, retired},
                                                          {latency, 1, issued},
                                                          {latency + 1u, 1, retired},
                                                          {latency + 1u, 2, issued},
                                                          {latency + 2u, 2, retired}}));
        EXPECT_EQ(state.lanes[0].registers[0], 42u);
        EXPECT_EQ(state.lanes[0].registers[2], 9u);
    }
}

TEST(CycleEngine, UniformBranchesFetchTheirTargetAfterControlWriteback) {
    const auto program = assemble("CMP p0, r1, r2\n"
                                  "BR p0, taken\n"
                                  "MOVI r0, 99\n"
                                  "taken: BRA end\n"
                                  "MOVI r0, 88\n"
                                  "end: HALT\n");
    WarpState state{std::vector<LaneState>(2), {}};
    CycleOptions options;
    options.latency.control = 2;
    options.trace = true;

    const auto result = run_cycle(program, state, options);

    EXPECT_EQ(result.cycles, 8u);
    EXPECT_EQ(result.in_flight_stalls, 3u);
    EXPECT_EQ(result.events, (std::vector<CycleEvent>{{0, 0, issued},
                                                      {1, 0, retired},
                                                      {1, 1, issued},
                                                      {3, 1, retired},
                                                      {3, 3, issued},
                                                      {5, 3, retired},
                                                      {5, 5, issued},
                                                      {7, 5, retired}}));
    EXPECT_EQ(state.pc, 5u);
    EXPECT_EQ(state.lanes[0].registers[0], 0u);
}

TEST(CycleEngine, MatchesIndependentReferenceForAllTimedOpcodes) {
    const auto program = assemble("MOVI r31, 33\n"
                                  "ADD r3, r1, r2\n"
                                  "SUB r4, r1, r2\n"
                                  "MUL r5, r1, r2\n"
                                  "AND r6, r3, r4\n"
                                  "OR r7, r3, r4\n"
                                  "XOR r8, r5, r6\n"
                                  "SHL r9, r1, r31\n"
                                  "SHR r10, r1, r31\n"
                                  "MOV r0, r10\n"
                                  "CMP p0, r31, r2\n"
                                  "BR p0, done\n"
                                  "MOVI r11, 99\n"
                                  "BRA done\n"
                                  "done: HALT\n");

    for (const bool branch_taken : {false, true}) {
        SCOPED_TRACE(branch_taken);
        WarpState reference{std::vector<LaneState>(8), {0x11, 0x22}};
        for (std::size_t lane = 0; lane < reference.lanes.size(); ++lane) {
            reference.lanes[lane].registers[1] = 0xffffffffu - static_cast<std::uint32_t>(lane);
            reference.lanes[lane].registers[2] = branch_taken ? 33u : 17u;
        }
        auto timed = reference;
        auto traced = reference;
        run_functional(program, reference);

        CycleOptions options;
        options.latency = {2, 4, 3};
        auto without_trace = run_cycle(program, timed, options);
        options.trace = true;
        auto with_trace = run_cycle(program, traced, options);

        EXPECT_EQ(timed, reference);
        EXPECT_EQ(traced, reference);
        EXPECT_EQ(with_trace.retired, reference.instructions_executed);
        EXPECT_EQ(with_trace.issued, with_trace.retired);
        EXPECT_EQ(with_trace.events.size(), 2u * with_trace.retired);
        EXPECT_TRUE(without_trace.events.empty());
        with_trace.events.clear();
        EXPECT_EQ(with_trace, without_trace);
    }
}

TEST(CycleEngine, CycleLimitPreservesOnlyRetiredWrites) {
    const auto program = assemble("MOVI r0, 5\nMUL r0, r0, r0\nHALT");
    WarpState state{std::vector<LaneState>(1), {}};
    CycleOptions options;
    options.cycle_limit = 3;

    EXPECT_THROW(static_cast<void>(run_cycle(program, state, options)), std::runtime_error);
    EXPECT_EQ(state.pc, 1u);
    EXPECT_EQ(state.lanes[0].registers[0], 5u);
    EXPECT_EQ(state.instructions_executed, 1u);
    EXPECT_FALSE(state.halted);
}

TEST(CycleEngine, LastAllowedCycleCanRetireHalt) {
    const auto program = assemble("HALT");
    WarpState state{std::vector<LaneState>(1), {}};
    CycleOptions options;
    options.cycle_limit = 2;

    EXPECT_EQ(run_cycle(program, state, options).cycles, 2u);
    EXPECT_TRUE(state.halted);
    EXPECT_EQ(run_cycle(program, state, options), opensm::CycleResult{});
}

TEST(CycleEngine, BudgetBoundsAnInfiniteBranchLoop) {
    const auto program = assemble("loop: BRA loop");
    WarpState state{std::vector<LaneState>(1), {}};
    CycleOptions options;
    options.cycle_limit = 4;

    EXPECT_THROW(static_cast<void>(run_cycle(program, state, options)), std::runtime_error);
    EXPECT_EQ(state.instructions_executed, 3u);
    EXPECT_EQ(state.pc, 0u);
}

TEST(CycleEngine, UnsupportedInstructionsAndDivergenceHaveNoEffects) {
    for (const auto source : {"LOAD r0, [r1]", "STORE [r0], r1", "BAR", "BR p0, end\nend: HALT"}) {
        SCOPED_TRACE(source);
        const auto program = assemble(source);
        WarpState state{std::vector<LaneState>(2), {0, 0, 0, 0}};
        state.lanes[1].predicates[0] = true;
        const auto initial = state;
        EXPECT_THROW(static_cast<void>(run_cycle(program, state)), std::runtime_error);
        EXPECT_EQ(state, initial);
    }
}

TEST(CycleEngine, ReportsFallThroughAfterTheLastInstructionRetires) {
    WarpState state{std::vector<LaneState>(1), {}};
    const auto program = assemble("MOVI r0, 5");
    EXPECT_THROW(static_cast<void>(run_cycle(program, state)), std::runtime_error);
    EXPECT_EQ(state.pc, 1u);
    EXPECT_EQ(state.lanes[0].registers[0], 5u);
    EXPECT_EQ(state.instructions_executed, 1u);
}

TEST(CycleEngine, RejectsInvalidLaunchAndTimingOptions) {
    const auto program = assemble("HALT");
    for (const auto lanes : {0u, 9u}) {
        WarpState state{std::vector<LaneState>(lanes), {}};
        EXPECT_THROW(static_cast<void>(run_cycle(program, state)), std::invalid_argument);
    }

    WarpState state{std::vector<LaneState>(1), {}};
    constexpr std::array invalid_options{CycleOptions{{0, 3, 1}, 4}, CycleOptions{{1, 0, 1}, 4},
                                         CycleOptions{{1, 3, 0}, 4}, CycleOptions{{1, 3, 1}, 0}};
    for (const auto &options : invalid_options) {
        EXPECT_THROW(static_cast<void>(run_cycle(program, state, options)), std::invalid_argument);
    }
}

} // namespace
