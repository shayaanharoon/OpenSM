#ifndef OPENSM_CYCLE_REPORT_HPP
#define OPENSM_CYCLE_REPORT_HPP

#include "opensm/core/cycle.hpp"

#include <string>

namespace opensm {

[[nodiscard]] std::string cycle_report(const CycleResult &result,
                                       std::span<const GridBlock> blocks);
[[nodiscard]] std::string cycle_report(const CycleResult &result, std::span<const WarpState> warps,
                                       bool scheduled);

} // namespace opensm

#endif
