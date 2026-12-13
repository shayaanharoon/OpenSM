#ifndef OPENSM_CORE_TIMED_MEMORY_HPP
#define OPENSM_CORE_TIMED_MEMORY_HPP

#include "opensm/core/warp_state.hpp"
#include "opensm/memory/timing.hpp"

#include <array>
#include <optional>
#include <span>

namespace opensm::detail {

struct MemoryAccess {
    std::array<std::size_t, max_warp_lanes> addresses{};
    std::array<std::uint32_t, max_warp_lanes> values{};
    std::size_t reg{};
    std::uint32_t mask{};
    bool shared{};
    bool store{};
    bool uses_fabric{};
    std::uint64_t latency{};
};

class MemoryFabric {
  public:
    MemoryFabric(std::span<std::uint8_t> global, MemoryConfig config);
    [[nodiscard]] bool ready(std::uint64_t cycle) const;

  private:
    friend class MemoryTiming;
    std::span<std::uint8_t> global_;
    MemoryConfig config_;
    std::vector<std::optional<std::size_t>> l2_;
    std::uint64_t issued_{};
    std::uint64_t latency_{};
};

class MemoryTiming {
  public:
    explicit MemoryTiming(MemoryFabric &fabric);
    [[nodiscard]] bool fabric_busy(std::uint64_t cycle) const;
    [[nodiscard]] bool can_issue(std::uint64_t cycle, const isa::Instruction &instruction,
                                 const WarpState &warp, std::uint32_t mask) const;
    [[nodiscard]] MemoryAccess issue(const isa::Instruction &instruction, const WarpState &warp,
                                     std::uint32_t mask, std::span<const std::uint8_t> shared,
                                     MemoryStats &stats);
    void retire(const MemoryAccess &access, WarpState &warp, std::span<std::uint8_t> shared);
    void reserve(const MemoryAccess &access, std::uint64_t cycle);

  private:
    [[nodiscard]] std::uint64_t service(MemoryAccess &access, MemoryStats &stats);

    MemoryFabric &fabric_;
    std::vector<std::optional<std::size_t>> l1_;
};

} // namespace opensm::detail

#endif
