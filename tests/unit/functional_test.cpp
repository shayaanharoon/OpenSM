#include "opensm/core/functional.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {

using opensm::LaneState;
using opensm::run_functional;
using opensm::WarpState;
using opensm::isa::assemble;

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
WarpState state_with(std::size_t lanes, std::size_t bytes = 16) {
    return {std::vector<LaneState>(lanes), std::vector<std::uint8_t>(bytes)};
}

TEST(Functional, WrapsIntegerArithmeticAndSupportsAliasing) {
    const auto program = assemble("MOVI r1, 0xffffffff\n"
                                  "MOVI r2, 2\n"
                                  "ADD r3, r1, r2\n"
                                  "SUB r4, r0, r2\n"
                                  "MUL r1, r1, r2\n"
                                  "MOV r0, r1\n"
                                  "HALT\n");
    auto state = state_with(8);
    run_functional(program, state);
    for (const auto &lane : state.lanes) {
        EXPECT_EQ(lane.registers[0], 0xfffffffeu);
        EXPECT_EQ(lane.registers[1], 0xfffffffeu);
        EXPECT_EQ(lane.registers[3], 1u);
        EXPECT_EQ(lane.registers[4], 0xfffffffeu);
    }
    EXPECT_TRUE(state.halted);
    EXPECT_EQ(state.pc, 6u);
    EXPECT_EQ(state.instructions_executed, 7u);
}

TEST(Functional, ProvidesBitwiseAndLogicalMaskedShifts) {
    const auto program = assemble("MOVI r1, 0x8000000a\n"
                                  "MOVI r2, 0x0000000c\n"
                                  "AND r3, r1, r2\n"
                                  "OR r4, r1, r2\n"
                                  "XOR r5, r1, r2\n"
                                  "MOVI r6, 33\n"
                                  "SHL r7, r1, r6\n"
                                  "SHR r8, r1, r6\n"
                                  "MOVI r6, 32\n"
                                  "SHR r9, r1, r6\n"
                                  "MOVI r6, 31\n"
                                  "SHL r10, r2, r6\n"
                                  "SHR r11, r1, r6\n"
                                  "HALT\n");
    auto state = state_with(1);
    run_functional(program, state);
    const auto &r = state.lanes[0].registers;
    EXPECT_EQ(r[3], 0x8u);
    EXPECT_EQ(r[4], 0x8000000eu);
    EXPECT_EQ(r[5], 0x80000006u);
    EXPECT_EQ(r[7], 0x14u);
    EXPECT_EQ(r[8], 0x40000005u);
    EXPECT_EQ(r[9], 0x8000000au);
    EXPECT_EQ(r[10], 0u);
    EXPECT_EQ(r[11], 1u);
}

TEST(Functional, HandlesComparisonsAndUniformBranches) {
    const auto program = assemble("MOVI r1, 1\n"
                                  "CMP p0, r0, r1\n"
                                  "BR p0, bad\n"
                                  "CMP p7, r1, r1\n"
                                  "BR p7, good\n"
                                  "bad: HALT\n"
                                  "good: MOVI r0, 42\n"
                                  "BRA done\n"
                                  "MOVI r0, 99\n"
                                  "done: HALT\n");
    auto state = state_with(2);
    run_functional(program, state);
    for (const auto &lane : state.lanes) {
        EXPECT_FALSE(lane.predicates[0]);
        EXPECT_TRUE(lane.predicates[7]);
        EXPECT_EQ(lane.registers[0], 42u);
    }
    EXPECT_EQ(state.instructions_executed, 8u);
}

TEST(Functional, KeepsLaneRegistersIndependentAndMemoryLittleEndian) {
    const auto program = assemble("STORE [r1 - 4], r2\n"
                                  "LOAD r0, [r1 + 0]\n"
                                  "HALT\n");
    auto state = state_with(2);
    state.lanes[0].registers[1] = 8;
    state.lanes[0].registers[2] = 0x12345678u;
    state.lanes[1].registers[1] = 4;
    state.lanes[1].registers[2] = 0xabcdef01u;
    state.global_memory[8] = 7;
    run_functional(program, state);
    EXPECT_EQ(state.lanes[0].registers[0], 7u);
    EXPECT_EQ(state.lanes[1].registers[0], 0x12345678u);
    EXPECT_EQ(state.global_memory, (std::vector<std::uint8_t>{0x01, 0xef, 0xcd, 0xab, 0x78, 0x56,
                                                              0x34, 0x12, 7, 0, 0, 0, 0, 0, 0, 0}));
}

TEST(Functional, AllowsMultipleLanesToLoadTheLastWord) {
    const auto program = assemble("LOAD r0, [r1]\nHALT");
    auto state = state_with(2, 4);
    state.global_memory = {0xff, 0, 0, 0x80};
    run_functional(program, state);
    EXPECT_EQ(state.lanes[0].registers[0], 0x800000ffu);
    EXPECT_EQ(state.lanes[1].registers[0], 0x800000ffu);
}

TEST(Functional, RejectsAddressFaultsBeforeUpdatingAnyLane) {
    struct FaultCase {
        std::string_view source;
        std::uint32_t bad_address;
    };
    constexpr std::array cases{
        FaultCase{"STORE [r1], r2", 1u},     FaultCase{"STORE [r1], r2", 16u},
        FaultCase{"STORE [r1], r2", 12u},    FaultCase{"STORE [r1 + 4], r2", 0xffffffffu},
        FaultCase{"STORE [r1 - 4], r2", 0u}, FaultCase{"LOAD r0, [r1]", 12u},
    };
    for (const auto &[source, bad_address] : cases) {
        SCOPED_TRACE(source);
        SCOPED_TRACE(bad_address);
        const auto program = assemble(source);
        auto state = state_with(2, 15);
        state.lanes[0].registers[0] = 0xffu;
        state.lanes[0].registers[1] = 4u;
        state.lanes[0].registers[2] = 0x42u;
        state.lanes[1].registers[1] = bad_address;
        const auto initial = state;
        EXPECT_THROW(run_functional(program, state), std::runtime_error);
        EXPECT_EQ(state, initial);
    }
}

TEST(Functional, RejectsConflictingSameWordStoresBeforeAnyEffects) {
    const auto program = assemble("STORE [r0], r1\nHALT");
    auto state = state_with(2);
    state.lanes[0].registers[1] = 11u;
    state.lanes[1].registers[1] = 22u;
    const auto initial = state;
    EXPECT_THROW(run_functional(program, state), std::runtime_error);
    EXPECT_EQ(state, initial);
}

TEST(Functional, RejectsDivergenceAndBarrierWithoutUpdatingState) {
    for (const auto source : {"BR p0, end\nend: HALT", "BAR\nHALT"}) {
        SCOPED_TRACE(source);
        const auto program = assemble(source);
        auto state = state_with(2);
        state.lanes[0].predicates[0] = true;
        const auto initial = state;
        EXPECT_THROW(run_functional(program, state), std::runtime_error);
        EXPECT_EQ(state, initial);
    }
}

TEST(Functional, ReportsFallThroughAndBoundsInfiniteLoops) {
    auto fall_through = state_with(1);
    EXPECT_THROW(run_functional(assemble("MOVI r0, 1"), fall_through), std::runtime_error);
    EXPECT_EQ(fall_through.pc, 1u);
    EXPECT_EQ(fall_through.instructions_executed, 1u);
    EXPECT_FALSE(fall_through.halted);

    auto loop = state_with(1);
    EXPECT_THROW(run_functional(assemble("again: BRA again"), loop, 3), std::runtime_error);
    EXPECT_EQ(loop.pc, 0u);
    EXPECT_EQ(loop.instructions_executed, 3u);
    EXPECT_FALSE(loop.halted);
}

TEST(Functional, ResumesAndProducesIdenticalFinalStateFromIdenticalInputs) {
    const auto program = assemble("MOVI r0, 42\nHALT");
    auto whole_run = state_with(8);
    auto interrupted = whole_run;
    run_functional(program, whole_run);
    EXPECT_THROW(run_functional(program, interrupted, 1), std::runtime_error);
    run_functional(program, interrupted, 2);
    EXPECT_EQ(interrupted, whole_run);
    run_functional(program, interrupted, 2);
    EXPECT_EQ(interrupted, whole_run);
}

TEST(Functional, RejectsInvalidActiveLaneCounts) {
    const auto program = assemble("HALT");
    auto empty = state_with(0);
    auto too_wide = state_with(9);
    EXPECT_THROW(run_functional(program, empty), std::invalid_argument);
    EXPECT_THROW(run_functional(program, too_wide), std::invalid_argument);
}

} // namespace
