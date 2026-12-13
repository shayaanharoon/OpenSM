#ifndef OPENSM_SCHEDULER_WARP_SCHEDULER_HPP
#define OPENSM_SCHEDULER_WARP_SCHEDULER_HPP

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace opensm {

inline constexpr std::size_t max_resident_warps = 8;

enum class SchedulerPolicy : std::uint8_t {
    round_robin,
    greedy_then_oldest,
    oldest_ready,
    two_level,
    adaptive_memory_aware
};

enum class WarpReadiness : std::uint8_t {
    ready,
    halted,
    raw,
    waw,
    control,
    structural,
    barrier,
    memory,
    fabric
};

inline constexpr std::uint8_t adaptive_deferral_limit = 4;

struct MemoryPressure {
    std::bitset<max_resident_warps> global_candidates;
    bool busy{};
};

class WarpScheduler {
  public:
    explicit WarpScheduler(SchedulerPolicy policy);
    [[nodiscard]] std::optional<std::size_t> select(std::span<const WarpReadiness> readiness,
                                                    const MemoryPressure &pressure = {});

  private:
    [[nodiscard]] std::optional<std::size_t>
    select_adaptive(std::span<const WarpReadiness> readiness, const MemoryPressure &pressure);

    SchedulerPolicy policy_;
    std::optional<std::size_t> last_issued_;
    std::bitset<max_resident_warps> active_{0b11u};
    std::array<std::uint8_t, max_resident_warps> deferred_{};
};

} // namespace opensm

#endif
