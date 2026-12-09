#ifndef OPENSM_CORE_CYCLE_HPP
#define OPENSM_CORE_CYCLE_HPP

#include "opensm/core/warp_state.hpp"
#include "opensm/memory/timing.hpp"
#include "opensm/scheduler/warp_scheduler.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace opensm {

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
    bool operator==(const SchedulerStalls &) const = default;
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
    bool operator==(const CycleResult &) const = default;
};

// Each call starts a fresh timeline. Only retired instructions modify architectural state.
[[nodiscard]] CycleResult run_cycle(const isa::Program &program, WarpState &state,
                                    CycleOptions options = {});

// All warps are resident from cycle zero and use the same immutable program.
// The span index is the stable warp ID.
[[nodiscard]] CycleResult run_sm(const isa::Program &program, std::span<WarpState> warps,
                                 CycleOptions options = {}, BlockMemory *memory = nullptr);

} // namespace opensm

#endif
