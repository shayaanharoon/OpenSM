#ifndef OPENSM_CORE_FUNCTIONAL_HPP
#define OPENSM_CORE_FUNCTIONAL_HPP

#include "opensm/core/warp_state.hpp"

#include <cstddef>

namespace opensm {

inline constexpr std::size_t max_functional_lanes = max_warp_lanes;
inline constexpr std::size_t default_instruction_limit = 1'000'000;

// Advance one warp using the reference semantics. The limit is cumulative across calls.
void run_functional(const isa::Program &program, WarpState &state,
                    std::size_t instruction_limit = default_instruction_limit);

} // namespace opensm

#endif
