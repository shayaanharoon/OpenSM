#ifndef OPENSM_CORE_WARP_STATE_HPP
#define OPENSM_CORE_WARP_STATE_HPP

#include "opensm/isa/program.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace opensm {

inline constexpr std::size_t max_warp_lanes = 8;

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

} // namespace opensm

#endif
