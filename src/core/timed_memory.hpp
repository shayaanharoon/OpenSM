#ifndef OPENSM_CORE_TIMED_MEMORY_HPP
#define OPENSM_CORE_TIMED_MEMORY_HPP

#include "opensm/core/warp_state.hpp"
#include "opensm/memory/timing.hpp"

#include <array>
#include <optional>

namespace opensm::detail {

struct MemoryAccess {
    std::array<std::size_t, max_warp_lanes> addresses{};
    std::array<std::uint32_t, max_warp_lanes> values{};
    std::size_t reg{};
    std::uint32_t mask{};
    bool shared{};
    bool store{};
    std::uint64_t latency{};
};

class MemoryTiming {
  public:
    explicit MemoryTiming(BlockMemory &memory);
    [[nodiscard]] MemoryAccess issue(const isa::Instruction &instruction, const WarpState &warp,
                                     std::uint32_t mask, MemoryStats &stats);
    void retire(const MemoryAccess &access, WarpState &warp);

  private:
    [[nodiscard]] std::uint64_t service(const MemoryAccess &access, MemoryStats &stats);

    BlockMemory &memory_;
    std::vector<std::optional<std::size_t>> l1_;
    std::vector<std::optional<std::size_t>> l2_;
};

} // namespace opensm::detail

#endif
