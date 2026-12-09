#include "opensm/core/config.hpp"
#include "opensm/core/cycle.hpp"
#include "opensm/core/functional.hpp"

#include <gtest/gtest.h>

#include <array>
#include <stdexcept>
#include <vector>

namespace {

using opensm::BlockMemory;
using opensm::LaneState;
using opensm::WarpState;
using opensm::isa::assemble;

BlockMemory memory_fixture() {
    BlockMemory memory{std::vector<std::uint8_t>(64), std::vector<std::uint8_t>(32)};
    memory.config = {16, 1, 2, 2, 3, 5, 8, 2, 1};
    return memory;
}

TEST(TimedMemory, CoalescesOneLineAndChargesDifferentHitAndMissLatencies) {
    auto memory = memory_fixture();
    std::array warps{WarpState{std::vector<LaneState>(4), {}}};
    for (std::size_t lane = 0; lane < 4; ++lane) {
        warps[0].lanes[lane].registers[1] = static_cast<std::uint32_t>(lane * 4u);
        memory.global[lane * 4u] = static_cast<std::uint8_t>(lane + 1u);
    }

    const auto result =
        opensm::run_sm(assemble("LOAD r2, [r1]\nLOAD r0, [r1]\nHALT"), warps, {}, &memory);
    EXPECT_EQ(result.cycles, 16u);
    EXPECT_EQ(result.memory.global_instructions, 2u);
    EXPECT_EQ(result.memory.global_transactions, 2u);
    EXPECT_EQ(result.memory.l1_hits, 1u);
    EXPECT_EQ(result.memory.l1_misses, 1u);
    EXPECT_EQ(result.memory.l2_misses, 1u);
    EXPECT_EQ(result.memory.dram_read_bytes, 16u);
    for (std::size_t lane = 0; lane < 4; ++lane) {
        EXPECT_EQ(warps[0].lanes[lane].registers[0], lane + 1u);
    }
}

TEST(TimedMemory, SplitsLinesAndReusesL2AcrossL1Conflicts) {
    auto memory = memory_fixture();
    std::array warps{WarpState{std::vector<LaneState>(2), {}}};
    warps[0].lanes[1].registers[1] = 16;
    const auto split = opensm::run_sm(assemble("LOAD r0, [r1]\nHALT"), warps, {}, &memory);
    EXPECT_EQ(split.cycles, 26u);
    EXPECT_EQ(split.memory.global_transactions, 2u);

    warps[0] = WarpState{std::vector<LaneState>(1), {}};
    const auto program = assemble("LOAD r0, [r1]\nLOAD r0, [r1 + 16]\nLOAD r0, [r1]\n"
                                  "LOAD r0, [r1 + 32]\nLOAD r0, [r1]\nHALT");
    const auto caches = opensm::run_sm(program, warps, {}, &memory);
    EXPECT_EQ(caches.cycles, 55u);
    EXPECT_EQ(caches.memory.l1_misses, 5u);
    EXPECT_EQ(caches.memory.l2_hits, 1u);
    EXPECT_EQ(caches.memory.l2_misses, 4u);
    EXPECT_EQ(caches.memory.dram_read_bytes, 64u);
}

TEST(TimedMemory, SharedBanksSerializeDistinctWordsAndBroadcastIdenticalLoads) {
    auto memory = memory_fixture();
    std::array warps{WarpState{std::vector<LaneState>(2), {}}};
    warps[0].lanes[0].registers[2] = 13;
    warps[0].lanes[1].registers[1] = 8;
    warps[0].lanes[1].registers[2] = 17;
    const auto conflicts =
        opensm::run_sm(assemble("STS [r1], r2\nLDS r0, [r1]\nHALT"), warps, {}, &memory);
    EXPECT_EQ(conflicts.cycles, 6u);
    EXPECT_EQ(conflicts.memory.shared_conflict_cycles, 2u);
    EXPECT_EQ(conflicts.memory.dram_read_bytes, 0u);
    EXPECT_EQ(warps[0].lanes[0].registers[0], 13u);
    EXPECT_EQ(warps[0].lanes[1].registers[0], 17u);

    warps[0] = WarpState{std::vector<LaneState>(2), {}};
    const auto broadcast = opensm::run_sm(assemble("LDS r0, [r1]\nHALT"), warps, {}, &memory);
    EXPECT_EQ(broadcast.cycles, 3u);
    EXPECT_EQ(broadcast.memory.shared_conflict_cycles, 0u);
    EXPECT_EQ(warps[0].lanes[1].registers[0], 13u);
}

TEST(TimedMemory, StoresAreVisibleToAnotherWarpAfterABarrier) {
    auto memory = memory_fixture();
    std::array warps{WarpState{std::vector<LaneState>(1), {}},
                     WarpState{std::vector<LaneState>(1), {}}};
    warps[0].lanes[0].registers[2] = 0x12345678u;
    warps[1].lanes[0].predicates[0] = true;
    const auto program = assemble("BR p0, reader\nSTORE [r1], r2\n"
                                  "reader: BAR\nLOAD r0, [r1]\nHALT");
    const auto result = opensm::run_sm(program, warps, {}, &memory);
    EXPECT_EQ(result.barrier_releases, 1u);
    EXPECT_EQ(result.memory.dram_write_bytes, 4u);
    EXPECT_EQ(result.memory.dram_read_bytes, 16u);
    EXPECT_EQ(warps[0].lanes[0].registers[0], 0x12345678u);
    EXPECT_EQ(warps[1].lanes[0].registers[0], 0x12345678u);
    EXPECT_EQ(memory.global[0], 0x78u);
    EXPECT_EQ(memory.global[3], 0x12u);
}

TEST(TimedMemory, MaskedLanesDoNotAccessMemoryAndStoreFaultsDoNotWrite) {
    auto memory = memory_fixture();
    memory.global[0] = 42;
    std::array warps{WarpState{std::vector<LaneState>(2), {}}};
    warps[0].lanes[0].registers[1] = 3;
    warps[0].lanes[1].predicates[0] = true;
    const auto masked = assemble("BR p0, take, join\nBRA join\n"
                                 "take: LOAD r0, [r1]\njoin: HALT");
    const auto result = opensm::run_sm(masked, warps, {}, &memory);
    EXPECT_EQ(result.memory.global_transactions, 1u);
    EXPECT_EQ(warps[0].lanes[0].registers[0], 0u);
    EXPECT_EQ(warps[0].lanes[1].registers[0], 42u);

    const auto before = memory.global;
    warps[0] = WarpState{std::vector<LaneState>(2), {}};
    const auto store = assemble("STORE [r1], r0\nHALT");
    EXPECT_THROW(static_cast<void>(opensm::run_sm(store, warps, {}, &memory)), std::runtime_error);
    EXPECT_EQ(memory.global, before);
    EXPECT_EQ(warps[0].instructions_executed, 0u);
    warps[0].lanes[1].registers[1] = 64;
    EXPECT_THROW(static_cast<void>(opensm::run_sm(store, warps, {}, &memory)), std::runtime_error);
    EXPECT_EQ(memory.global, before);

    warps[0].lanes[1].registers[1] = 4;
    opensm::CycleOptions options;
    options.cycle_limit = 1;
    EXPECT_THROW(static_cast<void>(opensm::run_sm(store, warps, options, &memory)),
                 std::runtime_error);
    EXPECT_EQ(memory.global, before);
}

TEST(TimedMemory, AnotherWarpExecutesWhileThePortServicesALoad) {
    auto memory = memory_fixture();
    memory.global[0] = 11;
    std::array warps{WarpState{std::vector<LaneState>(1), {}},
                     WarpState{std::vector<LaneState>(1), {}}};
    warps[1].lanes[0].predicates[0] = true;
    warps[1].lanes[0].registers[2] = 6;
    warps[1].lanes[0].registers[3] = 7;
    opensm::CycleOptions options;
    options.trace = true;
    const auto result =
        opensm::run_sm(assemble("BR p0, math\nLOAD r0, [r1]\nHALT\nmath: MUL r0, r2, r3\nHALT"),
                       warps, options, &memory);
    EXPECT_EQ(result.cycles, 16u);
    ASSERT_EQ(result.events.size(), 12u);
    EXPECT_EQ(result.events[4], (opensm::CycleEvent{2, 1, opensm::CycleEventKind::issue, 0}));
    EXPECT_EQ(result.events[5], (opensm::CycleEvent{3, 3, opensm::CycleEventKind::issue, 1}));
    EXPECT_EQ(warps[0].lanes[0].registers[0], 11u);
    EXPECT_EQ(warps[1].lanes[0].registers[0], 42u);
}

TEST(TimedMemory, GlobalMemoryMatchesTheIndependentFunctionalReference) {
    auto memory = memory_fixture();
    memory.global[0] = 3;
    memory.global[4] = 5;
    WarpState reference{std::vector<LaneState>(2), memory.global};
    reference.lanes[1].registers[1] = 4;
    std::array warps{reference};
    const auto program = assemble("LOAD r0, [r1]\nADD r0, r0, r0\n"
                                  "STORE [r1 + 16], r0\nHALT");
    opensm::run_functional(program, reference);
    const auto timed = opensm::run_sm(program, warps, {}, &memory);
    EXPECT_EQ(timed.retired, reference.instructions_executed);
    EXPECT_EQ(warps[0].lanes, reference.lanes);
    EXPECT_EQ(memory.global, reference.global_memory);
}

TEST(TimedMemory, ValidatesSettingsAtBothEntryPoints) {
    const auto config = opensm::parse_cycle_config(
        R"({"sm_count":1,"warp_size":4,"resident_warps_per_sm":1,"memory":{"line_bytes":64,"shared_banks":4}})");
    ASSERT_TRUE(config.memory.has_value());
    const auto settings = config.memory.value_or(opensm::MemoryConfig{});
    EXPECT_EQ(settings.line_bytes, 64u);
    EXPECT_EQ(settings.shared_banks, 4u);
    for (auto description :
         {R"({"sm_count":1,"warp_size":4,"resident_warps_per_sm":1,"memory":{"line_bytes":12}})",
          R"({"sm_count":1,"warp_size":4,"resident_warps_per_sm":1,"memory":{"bad":1}})"}) {
        EXPECT_THROW(static_cast<void>(opensm::parse_cycle_config(description)), std::exception);
    }

    auto memory = memory_fixture();
    memory.config.dram_bytes_per_cycle = 0;
    std::array warps{WarpState{std::vector<LaneState>(1), {}}};
    EXPECT_THROW(static_cast<void>(opensm::run_sm(assemble("HALT"), warps, {}, &memory)),
                 std::invalid_argument);
}

} // namespace
