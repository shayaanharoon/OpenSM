#ifndef OPENSM_CORE_CONFIG_HPP
#define OPENSM_CORE_CONFIG_HPP

#include "opensm/core/cycle.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace opensm {

inline constexpr std::size_t default_warp_size = 8;
inline constexpr std::size_t cli_global_memory_bytes = std::size_t{64} * 1024;

struct FunctionalConfig {
    std::size_t warp_size = default_warp_size;
};

struct CycleConfig {
    FunctionalConfig launch;
    CycleOptions timing;
    std::size_t resident_warps = 1;
    std::optional<MemoryConfig> memory{};
    std::size_t sm_count = 1;
    std::size_t block_count = 1;
    std::size_t warps_per_block = 1;
};

[[nodiscard]] FunctionalConfig parse_functional_config(std::string_view source);
[[nodiscard]] CycleConfig parse_cycle_config(std::string_view source);

} // namespace opensm

#endif
