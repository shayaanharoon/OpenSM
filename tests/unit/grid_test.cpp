#include "opensm/core/config.hpp"
#include "opensm/core/cycle.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <vector>

namespace {

using opensm::CycleEvent;
using opensm::CycleEventKind;
using opensm::GridBlock;
using opensm::GridMemory;
using opensm::GridOptions;
using opensm::LaneState;
using opensm::WarpState;
using opensm::isa::assemble;

GridBlock make_block(std::size_t warps = 1) {
    return {std::vector<WarpState>(warps, WarpState{std::vector<LaneState>(1), {}}),
            std::vector<std::uint8_t>(16)};
}

TEST(Grid, DispatchesInBlockOrderAndReusesAnSmOnTheCompletionCycle) {
    const auto program = assemble("BLOCKID r0\nHALT");
    const std::vector initial(3, make_block());
    auto blocks = initial;
    GridOptions options;
    options.sm_count = 2;
    options.timing.trace = true;
    const auto result = opensm::run_grid(program, blocks, options);

    EXPECT_EQ(result.cycles, 5u);
    EXPECT_EQ(result.issued, 6u);
    EXPECT_EQ(result.retired, 6u);
    EXPECT_EQ(result.blocks,
              (std::vector<opensm::BlockPlacement>{{0, 0, 2}, {1, 0, 2}, {0, 2, 4}}));
    for (std::size_t id = 0; id < blocks.size(); ++id) {
        EXPECT_EQ(blocks[id].warps[0].lanes[0].registers[0], id);
    }
    ASSERT_EQ(result.events.size(), 12u);
    EXPECT_EQ(result.events[0], (CycleEvent{0, 0, CycleEventKind::issue, 0, 0, 0, 0}));
    EXPECT_EQ(result.events[1], (CycleEvent{0, 0, CycleEventKind::issue, 0, 0, 1, 1}));
    EXPECT_EQ(result.events[6], (CycleEvent{2, 1, CycleEventKind::retire, 0, 0, 0, 0}));
    EXPECT_EQ(result.events[7], (CycleEvent{2, 1, CycleEventKind::retire, 0, 0, 1, 1}));
    EXPECT_EQ(result.events[8], (CycleEvent{2, 0, CycleEventKind::issue, 0, 0, 0, 2}));

    auto repeat = initial;
    EXPECT_EQ(opensm::run_grid(program, repeat, options), result);
}

TEST(Grid, SharesL2AndSerializesMissesWhilePrivateL1HitsBypassTheFabric) {
    const auto program = assemble("LOAD r0, [r1]\nHALT");
    std::vector blocks(3, make_block());
    GridMemory memory{std::vector<std::uint8_t>(64), {16, 1, 2, 2, 3, 5, 8, 2, 1}};
    memory.global[0] = 42;
    GridOptions options;
    options.sm_count = 2;
    options.timing.trace = true;
    const auto result = opensm::run_grid(program, blocks, options, &memory);

    EXPECT_EQ(result.cycles, 19u);
    EXPECT_EQ(result.scheduler_stalls.fabric, 12u);
    EXPECT_EQ(result.memory.l1_hits, 1u);
    EXPECT_EQ(result.memory.l1_misses, 2u);
    EXPECT_EQ(result.memory.l2_hits, 1u);
    EXPECT_EQ(result.memory.l2_misses, 1u);
    EXPECT_EQ(result.memory.dram_read_bytes, 16u);
    EXPECT_EQ(result.blocks,
              (std::vector<opensm::BlockPlacement>{{0, 0, 13}, {1, 0, 18}, {0, 13, 16}}));
    for (const auto &block : blocks) {
        EXPECT_EQ(block.warps[0].lanes[0].registers[0], 42u);
    }
}

TEST(Grid, AStoreOnOneSmIsVisibleToTheNextFabricRequest) {
    const auto program = assemble("BR p0, consumer\nSTORE [r1], r2\nHALT\n"
                                  "consumer: LOAD r0, [r1]\nHALT");
    std::vector blocks(2, make_block());
    blocks[0].warps[0].lanes[0].registers[2] = 0x12345678u;
    blocks[1].warps[0].lanes[0].predicates[0] = true;
    GridMemory memory{std::vector<std::uint8_t>(64), {16, 1, 2, 2, 3, 5, 8, 2, 1}};
    GridOptions options;
    options.sm_count = 2;
    const auto result = opensm::run_grid(program, blocks, options, &memory);

    EXPECT_EQ(result.cycles, 26u);
    EXPECT_EQ(result.scheduler_stalls.fabric, 11u);
    EXPECT_EQ(result.memory.dram_read_bytes, 16u);
    EXPECT_EQ(result.memory.dram_write_bytes, 4u);
    EXPECT_EQ(blocks[1].warps[0].lanes[0].registers[0], 0x12345678u);
}

TEST(Grid, KeepsSharedBytesAndBarrierGenerationsLocalToEachBlock) {
    const auto program = assemble("WARPID r1\nCMP p0, r1, r3\nBR p0, writer\nBRA sync\n"
                                  "writer: BLOCKID r2\nADD r2, r2, r4\nSTS [r3], r2\n"
                                  "sync: BAR\nLDS r0, [r3]\nHALT");
    std::vector blocks(3, make_block(2));
    for (auto &block : blocks) {
        block.warps[0].lanes[0].registers[4] = 7;
    }
    GridMemory memory{std::vector<std::uint8_t>(16)};
    GridOptions options;
    options.sm_count = 2;
    options.resident_warps = 2;
    const auto result = opensm::run_grid(program, blocks, options, &memory);

    EXPECT_EQ(result.barrier_releases, 3u);
    EXPECT_EQ(result.memory.shared_instructions, 9u);
    EXPECT_EQ(result.memory.global_transactions, 0u);
    for (std::size_t id = 0; id < blocks.size(); ++id) {
        EXPECT_EQ(blocks[id].shared[0], 7u + id);
        for (const auto &warp : blocks[id].warps) {
            EXPECT_EQ(warp.lanes[0].registers[0], 7u + id);
        }
    }
}

TEST(Grid, ValidatesTheWholeLaunchBeforeIssuing) {
    std::vector blocks{make_block(), make_block(2)};
    GridOptions options;
    options.sm_count = 2;
    options.resident_warps = 1;

    EXPECT_THROW(static_cast<void>(opensm::run_grid(assemble("HALT"), blocks, options)),
                 std::invalid_argument);
    EXPECT_EQ(blocks[0].warps[0].instructions_executed, 0u);
    EXPECT_FALSE(blocks[0].warps[0].halted);
    options.resident_warps = 2;
    options.sm_count = opensm::max_sms + 1;
    EXPECT_THROW(static_cast<void>(opensm::run_grid(assemble("HALT"), blocks, options)),
                 std::invalid_argument);
}

TEST(Grid, ParsesGridDimensionsAndRejectsInvalidCapacity) {
    const auto config = opensm::parse_cycle_config(
        R"({"sm_count":2,"warp_size":4,"resident_warps_per_sm":8,"block_count":5,"warps_per_block":3})");
    EXPECT_EQ(config.sm_count, 2u);
    EXPECT_EQ(config.block_count, 5u);
    EXPECT_EQ(config.warps_per_block, 3u);
    for (const auto source :
         {R"({"sm_count":2,"warp_size":4,"resident_warps_per_sm":2,"warps_per_block":3})",
          R"({"sm_count":2,"warp_size":4,"resident_warps_per_sm":2,"block_count":0})"}) {
        EXPECT_THROW(static_cast<void>(opensm::parse_cycle_config(source)), std::runtime_error);
    }
}

} // namespace
