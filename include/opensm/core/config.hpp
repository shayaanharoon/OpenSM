#ifndef OPENSM_CORE_CONFIG_HPP
#define OPENSM_CORE_CONFIG_HPP

#include <cstddef>
#include <string_view>

namespace opensm {

inline constexpr std::size_t default_warp_size = 8;
inline constexpr std::size_t cli_global_memory_bytes = std::size_t{64} * 1024;

struct FunctionalConfig {
    std::size_t warp_size = default_warp_size;
};

[[nodiscard]] FunctionalConfig parse_functional_config(std::string_view source);

} // namespace opensm

#endif
