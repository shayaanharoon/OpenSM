#include "cycle_report.hpp"

#include <nlohmann/json.hpp>

namespace opensm {
namespace {

using Json = nlohmann::json;

Json summary(const CycleResult &result, bool scheduled) {
    const auto &s = result.scheduler_stalls;
    const auto &m = result.memory;
    const auto &e = result.execution;
    auto events = Json::array();
    for (const auto &event : result.events) {
        events.push_back({{"cycle", event.cycle},
                          {"kind", event.kind == CycleEventKind::issue ? "issue" : "retire"},
                          {"sm", event.sm},
                          {"block", event.block},
                          {"warp", event.warp},
                          {"pc", event.pc},
                          {"partial_mask", event.partial_mask}});
    }
    return {
        {"schema_version", 1},
        {"model", scheduled ? "scheduled" : "serial"},
        {"cycles", result.cycles},
        {"issued", result.issued},
        {"retired", result.retired},
        {"barrier_releases", result.barrier_releases},
        {"stalls",
         {{"raw", s.raw},
          {"waw", s.waw},
          {"control", s.control},
          {"structural", s.structural},
          {"barrier", s.barrier},
          {"memory", s.memory},
          {"fabric", s.fabric},
          {"no_issue_sm_cycles", s.no_issue},
          {"serial_in_flight", result.in_flight_stalls}}},
        {"memory",
         {{"global_instructions", m.global_instructions},
          {"global_transactions", m.global_transactions},
          {"l1_hits", m.l1_hits},
          {"l1_misses", m.l1_misses},
          {"l2_hits", m.l2_hits},
          {"l2_misses", m.l2_misses},
          {"dram_read_bytes", m.dram_read_bytes},
          {"dram_write_bytes", m.dram_write_bytes},
          {"shared_instructions", m.shared_instructions},
          {"shared_conflict_cycles", m.shared_conflict_cycles}}},
        {"execution",
         {{"active_lane_instructions", e.active_lane_instructions},
          {"lane_instruction_slots", e.lane_instruction_slots},
          {"occupied_sm_cycles", e.occupied_sm_cycles},
          {"resident_warp_cycles", e.resident_warp_cycles},
          {"eligible_wait_warp_cycles", e.eligible_wait_warp_cycles},
          {"max_eligible_wait_cycles", e.max_eligible_wait_cycles},
          {"unit_busy_sm_cycles",
           {{"alu", e.unit_busy_cycles[0]},
            {"multiply", e.unit_busy_cycles[1]},
            {"control", e.unit_busy_cycles[2]},
            {"memory", e.unit_busy_cycles[3]}}}}},
        {"trace", std::move(events)},
    };
}

Json warp_outputs(std::span<const WarpState> warps) {
    auto outputs = Json::array();
    for (const auto &warp : warps) {
        auto lanes = Json::array();
        for (const auto &lane : warp.lanes) {
            lanes.push_back(lane.registers[0]);
        }
        outputs.push_back(std::move(lanes));
    }
    return outputs;
}

} // namespace

std::string cycle_report(const CycleResult &result, std::span<const GridBlock> blocks) {
    auto report = summary(result, true);
    auto outputs = Json::array();
    for (std::size_t id = 0; id < blocks.size(); ++id) {
        const auto &placement = result.blocks.at(id);
        outputs.push_back({{"id", id},
                           {"sm", placement.sm},
                           {"admitted", placement.admitted},
                           {"completed", placement.completed},
                           {"r0", warp_outputs(blocks[id].warps)}});
    }
    report["blocks"] = std::move(outputs);
    return report.dump();
}

std::string cycle_report(const CycleResult &result, std::span<const WarpState> warps,
                         bool scheduled) {
    auto report = summary(result, scheduled);
    const auto completion = result.cycles == 0 ? 0 : result.cycles - 1;
    report["blocks"] = Json::array({{{"id", 0},
                                     {"sm", 0},
                                     {"admitted", 0},
                                     {"completed", completion},
                                     {"r0", warp_outputs(warps)}}});
    return report.dump();
}

} // namespace opensm
