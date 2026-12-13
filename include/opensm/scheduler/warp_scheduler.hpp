#ifndef OPENSM_SCHEDULER_WARP_SCHEDULER_HPP
#define OPENSM_SCHEDULER_WARP_SCHEDULER_HPP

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
    two_level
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

class WarpScheduler {
  public:
    explicit WarpScheduler(SchedulerPolicy policy);
    [[nodiscard]] std::optional<std::size_t> select(std::span<const WarpReadiness> readiness);

  private:
    SchedulerPolicy policy_;
    std::optional<std::size_t> last_issued_;
    std::bitset<max_resident_warps> active_{0b11u};
};

} // namespace opensm

#endif
