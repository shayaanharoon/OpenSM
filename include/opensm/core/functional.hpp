#ifndef OPENSM_CORE_FUNCTIONAL_HPP
#define OPENSM_CORE_FUNCTIONAL_HPP

#include "opensm/isa/program.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace opensm {

inline constexpr std::size_t max_functional_lanes = 8;
inline constexpr std::size_t default_instruction_limit = 1'000'000;

struct LaneState {
    std::array<std::uint32_t, isa::register_count> registers{};
    std::array<bool, isa::predicate_count> predicates{};
    bool operator==(const LaneState &) const = default;
};

struct WarpState {
    std::vector<LaneState> lanes;
    std::vector<std::uint8_t> global_memory;
    std::size_t pc{};
    std::size_t instructions_executed{};
    bool halted{};
    bool operator==(const WarpState &) const = default;
};

// Advance one warp using the reference semantics. The limit is cumulative across calls.
void run_functional(const isa::Program &program, WarpState &state,
                    std::size_t instruction_limit = default_instruction_limit);

} // namespace opensm

#endif
