#include "opensm/scheduler/warp_scheduler.hpp"

#include <stdexcept>

namespace opensm {

WarpScheduler::WarpScheduler(SchedulerPolicy policy) : policy_{policy} {
    switch (policy) {
    case SchedulerPolicy::round_robin:
    case SchedulerPolicy::greedy_then_oldest:
    case SchedulerPolicy::oldest_ready:
    case SchedulerPolicy::two_level:
        return;
    }
    throw std::invalid_argument("unknown scheduler policy");
}

std::optional<std::size_t> WarpScheduler::select(std::span<const WarpReadiness> readiness) {
    if (readiness.empty() || readiness.size() > max_resident_warps) {
        throw std::invalid_argument("scheduler requires one to eight resident warps");
    }
    const auto first = (last_issued_ && *last_issued_ < readiness.size())
                           ? (*last_issued_ + 1) % readiness.size()
                           : 0;
    const auto ready = [&](std::size_t id) { return readiness[id] == WarpReadiness::ready; };

    if (policy_ == SchedulerPolicy::greedy_then_oldest && last_issued_ &&
        *last_issued_ < readiness.size() && ready(*last_issued_)) {
        return last_issued_;
    }

    if (policy_ == SchedulerPolicy::two_level) {
        for (std::size_t id = 0; id < readiness.size(); ++id) {
            if (!active_.test(id) || ready(id) || readiness[id] == WarpReadiness::structural) {
                continue;
            }
            for (std::size_t other = 0; other < readiness.size(); ++other) {
                if (!active_.test(other) && ready(other)) {
                    active_.reset(id);
                    active_.set(other);
                    break;
                }
            }
        }
    }

    const bool rotate =
        policy_ == SchedulerPolicy::round_robin || policy_ == SchedulerPolicy::two_level;
    for (std::size_t offset = 0; offset < readiness.size(); ++offset) {
        const auto id = rotate ? (first + offset) % readiness.size() : offset;
        if (ready(id) && (policy_ != SchedulerPolicy::two_level || active_.test(id))) {
            last_issued_ = id;
            return id;
        }
    }
    return std::nullopt;
}

} // namespace opensm
