#include "opensm/scheduler/warp_scheduler.hpp"

#include <stdexcept>

namespace opensm {

WarpScheduler::WarpScheduler(SchedulerPolicy policy) : policy_{policy} {
    switch (policy) {
    case SchedulerPolicy::round_robin:
    case SchedulerPolicy::greedy_then_oldest:
    case SchedulerPolicy::oldest_ready:
    case SchedulerPolicy::two_level:
    case SchedulerPolicy::adaptive_memory_aware:
        return;
    }
    throw std::invalid_argument("unknown scheduler policy");
}

std::optional<std::size_t> WarpScheduler::select(std::span<const WarpReadiness> readiness,
                                                 const MemoryPressure &pressure) {
    if (readiness.empty() || readiness.size() > max_resident_warps) {
        throw std::invalid_argument("scheduler requires one to eight resident warps");
    }
    if (policy_ == SchedulerPolicy::adaptive_memory_aware) {
        return select_adaptive(readiness, pressure);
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

std::optional<std::size_t> WarpScheduler::select_adaptive(std::span<const WarpReadiness> readiness,
                                                          const MemoryPressure &pressure) {
    const auto first = last_issued_.has_value() ? (*last_issued_ + 1) % readiness.size() : 0;
    std::optional<std::size_t> chosen;
    int best_priority = -1;
    for (std::size_t offset = 0; offset < readiness.size(); ++offset) {
        const auto id = (first + offset) % readiness.size();
        if (readiness[id] != WarpReadiness::ready) {
            continue;
        }
        int priority = 1;
        if (deferred_[id] == adaptive_deferral_limit) {
            priority = 2;
        } else if (pressure.busy && pressure.global_candidates.test(id)) {
            priority = 0;
        }
        if (priority > best_priority) {
            chosen = id;
            best_priority = priority;
        }
    }

    for (std::size_t id = 0; id < readiness.size(); ++id) {
        if (readiness[id] != WarpReadiness::ready || chosen == id) {
            deferred_[id] = 0;
        } else if (deferred_[id] < adaptive_deferral_limit) {
            ++deferred_[id];
        }
    }
    if (chosen) {
        last_issued_ = chosen;
    }
    return chosen;
}

} // namespace opensm
