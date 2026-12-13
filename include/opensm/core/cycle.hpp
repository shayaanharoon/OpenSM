#ifndef OPENSM_CORE_CYCLE_HPP
#define OPENSM_CORE_CYCLE_HPP

#include "opensm/core/warp_state.hpp"
#include "opensm/memory/timing.hpp"
#include "opensm/scheduler/warp_scheduler.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace opensm {

inline constexpr std::size_t max_sms = 32;
inline constexpr std::size_t max_grid_blocks = 1024;

struct CycleLatencies {
    std::uint32_t alu = 1;
    std::uint32_t multiply = 3;
    std::uint32_t control = 1;
};

struct CycleOptions {
    CycleLatencies latency;
    std::uint64_t cycle_limit = 1'000'000;
    bool trace = false;
    std::optional<SchedulerPolicy> scheduler{};
};

enum class CycleEventKind : std::uint8_t { issue, retire };

struct CycleEvent {
    std::uint64_t cycle;
    std::size_t pc;
    CycleEventKind kind;
    std::size_t warp{};
    std::uint32_t partial_mask{};
    std::size_t sm{};
    std::size_t block{};
    bool operator==(const CycleEvent &) const = default;
};

struct SchedulerStalls {
    std::uint64_t raw{};
    std::uint64_t waw{};
    std::uint64_t control{};
    std::uint64_t structural{};
    std::uint64_t no_issue{};
    std::uint64_t barrier{};
    std::uint64_t memory{};
    std::uint64_t fabric{};
    bool operator==(const SchedulerStalls &) const = default;
};

struct BlockPlacement {
    std::size_t sm{};
    std::uint64_t admitted{};
    std::uint64_t completed{};
    bool operator==(const BlockPlacement &) const = default;
};

struct GridBlock {
    std::vector<WarpState> warps;
    std::vector<std::uint8_t> shared;
};

struct GridOptions {
    std::size_t sm_count = 1;
    std::size_t resident_warps = max_resident_warps;
    CycleOptions timing{};
};

struct ExecutionCounters {
    std::uint64_t active_lane_instructions{};
    std::uint64_t lane_instruction_slots{};
    std::uint64_t occupied_sm_cycles{};
    std::uint64_t resident_warp_cycles{};
    std::uint64_t eligible_wait_warp_cycles{};
    std::uint64_t max_eligible_wait_cycles{};
    // ALU, multiply, control, memory.
    std::array<std::uint64_t, 4> unit_busy_cycles{};
    bool operator==(const ExecutionCounters &) const = default;
};

struct CycleResult {
    std::uint64_t cycles{};
    std::uint64_t issued{};
    std::uint64_t retired{};
    std::uint64_t in_flight_stalls{};
    std::vector<CycleEvent> events;
    SchedulerStalls scheduler_stalls;
    std::uint64_t barrier_releases{};
    MemoryStats memory;
    std::vector<BlockPlacement> blocks;
    ExecutionCounters execution;
    bool operator==(const CycleResult &) const = default;
};

// Each call starts a fresh timeline. Only retired instructions modify architectural state.
[[nodiscard]] CycleResult run_cycle(const isa::Program &program, WarpState &state,
                                    CycleOptions options = {});

// All warps are resident from cycle zero and use the same immutable program.
// The span index is the stable warp ID.
[[nodiscard]] CycleResult run_sm(const isa::Program &program, std::span<WarpState> warps,
                                 CycleOptions options = {}, BlockMemory *memory = nullptr);

// Block vector index is BLOCKID. Each block has private shared storage.
[[nodiscard]] CycleResult run_grid(const isa::Program &program, std::span<GridBlock> blocks,
                                   GridOptions options = {}, GridMemory *memory = nullptr);

} // namespace opensm

#endif
