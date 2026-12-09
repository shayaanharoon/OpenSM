#include "opensm/core/cycle.hpp"
#include "timed_memory.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <deque>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace opensm {
namespace {

using isa::Opcode;
using LaneMask = std::uint32_t;

LaneMask full_mask(const WarpState &warp) { return (LaneMask{1} << warp.lanes.size()) - 1; }

bool lane_active(LaneMask mask, std::size_t lane) { return (mask & (LaneMask{1} << lane)) != 0; }

struct ReconvergenceFrame {
    std::size_t entry;
    std::size_t join;
    LaneMask parent;
    LaneMask deferred;
};

struct IssueContext {
    std::size_t pc;
    LaneMask mask;
    bool scheduled = false;
};

template <typename Value> struct LaneWriteback {
    std::size_t destination;
    std::array<Value, max_warp_lanes> values{};
};

using RegisterWriteback = LaneWriteback<std::uint32_t>;
using PredicateWriteback = LaneWriteback<bool>;

struct PendingInstruction {
    std::uint64_t cycles_remaining;
    std::size_t next_pc;
    bool halts_warp{};
    bool barrier{};
    LaneMask mask{};
    std::optional<ReconvergenceFrame> split{};
    LaneMask taken{};
    std::optional<detail::MemoryAccess> memory{};
    std::variant<std::monostate, RegisterWriteback, PredicateWriteback> writeback{};
};

[[noreturn]] void issue_fault(const isa::Instruction &instruction, std::string_view reason) {
    throw std::runtime_error("line " + std::to_string(instruction.line) + ": " +
                             std::string{reason});
}

std::uint32_t execute_binary(Opcode opcode, std::uint32_t left, std::uint32_t right) {
    switch (opcode) {
    case Opcode::add:
        return static_cast<std::uint32_t>(std::uint64_t{left} + right);
    case Opcode::sub:
        return static_cast<std::uint32_t>(std::uint64_t{left} - right);
    case Opcode::mul:
        return static_cast<std::uint32_t>(std::uint64_t{left} * right);
    case Opcode::bit_and:
        return left & right;
    case Opcode::bit_or:
        return left | right;
    case Opcode::bit_xor:
        return left ^ right;
    case Opcode::shl:
        return static_cast<std::uint32_t>(std::uint64_t{left} << (right % 32u));
    case Opcode::shr:
        return left >> (right % 32u);
    default:
        throw std::logic_error("expected an M2 binary opcode");
    }
}

std::uint32_t latency_for(Opcode opcode, const CycleLatencies &latency) {
    switch (opcode) {
    case Opcode::mul:
        return latency.multiply;
    case Opcode::bra:
    case Opcode::br:
    case Opcode::halt:
    case Opcode::bar:
        return latency.control;
    default:
        return latency.alu;
    }
}

PendingInstruction issue(const isa::Instruction &instruction, const WarpState &state,
                         const CycleLatencies &latency, IssueContext context) {
    PendingInstruction pending{latency_for(instruction.opcode, latency), context.pc + 1};
    pending.mask = context.mask;
    switch (instruction.opcode) {
    case Opcode::add:
    case Opcode::sub:
    case Opcode::mul:
    case Opcode::bit_and:
    case Opcode::bit_or:
    case Opcode::bit_xor:
    case Opcode::shl:
    case Opcode::shr: {
        const auto [destination, left, right] = std::get<isa::Binary>(instruction.operands);
        RegisterWriteback writeback{destination};
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            const auto &registers = state.lanes[lane].registers;
            writeback.values[lane] =
                execute_binary(instruction.opcode, registers[left], registers[right]);
        }
        pending.writeback = writeback;
        break;
    }
    case Opcode::mov: {
        const auto [destination, source] = std::get<isa::Move>(instruction.operands);
        RegisterWriteback writeback{destination};
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            writeback.values[lane] = state.lanes[lane].registers[source];
        }
        pending.writeback = writeback;
        break;
    }
    case Opcode::movi: {
        const auto [destination, value] = std::get<isa::Immediate>(instruction.operands);
        RegisterWriteback writeback{destination};
        writeback.values.fill(value);
        pending.writeback = writeback;
        break;
    }
    case Opcode::laneid: {
        const auto destination = std::get<isa::LaneId>(instruction.operands).destination;
        RegisterWriteback writeback{destination};
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            writeback.values[lane] = static_cast<std::uint32_t>(lane);
        }
        pending.writeback = writeback;
        break;
    }
    case Opcode::cmp: {
        const auto [predicate, left, right] = std::get<isa::Compare>(instruction.operands);
        PredicateWriteback writeback{predicate};
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            const auto &registers = state.lanes[lane].registers;
            writeback.values[lane] = registers[left] == registers[right];
        }
        pending.writeback = writeback;
        break;
    }
    case Opcode::bra:
        pending.next_pc = std::get<isa::Branch>(instruction.operands).target;
        break;
    case Opcode::br: {
        const auto &branch = std::get<isa::ConditionalBranch>(instruction.operands);
        LaneMask taken{};
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            if (lane_active(context.mask, lane) && state.lanes[lane].predicates[branch.predicate]) {
                taken |= LaneMask{1} << lane;
            }
        }
        if (taken == 0) {
            break;
        }
        if (taken != context.mask) {
            if (!context.scheduled || !branch.join) {
                issue_fault(instruction,
                            "divergent BR requires an explicit join and scheduled execution");
            }
            if (branch.target != context.pc + 1) {
                pending.split = ReconvergenceFrame{context.pc + 1, *branch.join, context.mask,
                                                   context.mask & ~taken};
                pending.taken = taken;
            }
        }
        pending.next_pc = branch.target;
        break;
    }
    case Opcode::load:
    case Opcode::store:
    case Opcode::lds:
    case Opcode::sts:
        issue_fault(instruction, "memory operations require configured timed memory");
    case Opcode::bar:
        if (!context.scheduled) {
            issue_fault(instruction, "BAR requires scheduled execution");
        }
        pending.barrier = true;
        break;
    case Opcode::halt:
        pending.next_pc = context.pc;
        pending.halts_warp = true;
        break;
    }
    return pending;
}

void retire(const PendingInstruction &pending, WarpState &state) {
    if (const auto *registers = std::get_if<RegisterWriteback>(&pending.writeback)) {
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            if (lane_active(pending.mask, lane)) {
                state.lanes[lane].registers[registers->destination] = registers->values[lane];
            }
        }
    } else if (const auto *predicates = std::get_if<PredicateWriteback>(&pending.writeback)) {
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            if (lane_active(pending.mask, lane)) {
                state.lanes[lane].predicates[predicates->destination] = predicates->values[lane];
            }
        }
    }

    state.pc = pending.next_pc;
    state.halted = pending.halts_warp;
    ++state.instructions_executed;
}

enum class Unit : std::uint8_t { alu, multiply, control, memory };

using RegisterMask = std::bitset<isa::register_count + isa::predicate_count>;

struct RegisterAccess {
    RegisterMask reads;
    RegisterMask writes;
};

RegisterAccess register_access(const isa::Instruction &instruction) {
    const auto &operands = instruction.operands;
    RegisterAccess access;
    if (const auto *binary = std::get_if<isa::Binary>(&operands)) {
        access.reads.set(binary->left);
        access.reads.set(binary->right);
        access.writes.set(binary->destination);
    } else if (const auto *move = std::get_if<isa::Move>(&operands)) {
        access.reads.set(move->source);
        access.writes.set(move->destination);
    } else if (const auto *immediate = std::get_if<isa::Immediate>(&operands)) {
        access.writes.set(immediate->destination);
    } else if (const auto *lane = std::get_if<isa::LaneId>(&operands)) {
        access.writes.set(lane->destination);
    } else if (const auto *compare = std::get_if<isa::Compare>(&operands)) {
        access.reads.set(compare->left);
        access.reads.set(compare->right);
        access.writes.set(isa::register_count + compare->predicate);
    } else if (const auto *branch = std::get_if<isa::ConditionalBranch>(&operands)) {
        access.reads.set(isa::register_count + branch->predicate);
    } else if (const auto *memory = std::get_if<isa::Memory>(&operands)) {
        access.reads.set(memory->base);
        if (instruction.opcode == Opcode::store || instruction.opcode == Opcode::sts) {
            access.reads.set(memory->reg);
        } else {
            access.writes.set(memory->reg);
        }
    }
    return access;
}

Unit execution_unit(Opcode opcode) {
    switch (opcode) {
    case Opcode::mul:
        return Unit::multiply;
    case Opcode::bra:
    case Opcode::br:
    case Opcode::halt:
    case Opcode::bar:
        return Unit::control;
    case Opcode::load:
    case Opcode::store:
    case Opcode::lds:
    case Opcode::sts:
        return Unit::memory;
    default:
        return Unit::alu;
    }
}

struct FlightTiming {
    std::uint64_t issued{};
    std::uint64_t latency{};

    bool completed(std::uint64_t cycle) const { return cycle - issued >= latency; }
};

struct WarpOperation {
    FlightTiming timing;
    PendingInstruction effects;
    RegisterMask writes;
    bool control;
};

struct ResidentWarp {
    std::size_t fetch_pc{};
    std::deque<WarpOperation> operations;
    RegisterMask reserved;
    LaneMask mask{};
    std::vector<ReconvergenceFrame> paths;
    bool waiting_at_barrier{};
};

void validate_path(const isa::Instruction &instruction, const PendingInstruction &effects,
                   const ResidentWarp &resident) {
    if (resident.paths.empty()) {
        return;
    }
    const auto &frame = resident.paths.back();
    if (effects.barrier || effects.halts_warp) {
        issue_fault(instruction, "BAR and HALT require all warp lanes to reconverge");
    }
    if (effects.next_pc < frame.entry || effects.next_pc > frame.join ||
        (effects.split && effects.split->join > frame.join)) {
        issue_fault(instruction, "control flow leaves its divergent region before reconvergence");
    }
}

void advance_paths(ResidentWarp &resident, WarpState &warp) {
    while (resident.operations.empty() && !resident.paths.empty() &&
           resident.fetch_pc == resident.paths.back().join) {
        auto &frame = resident.paths.back();
        if (frame.deferred != 0) {
            resident.mask = std::exchange(frame.deferred, 0);
            resident.fetch_pc = frame.entry;
            warp.pc = resident.fetch_pc;
            return;
        }
        resident.mask = frame.parent;
        resident.paths.pop_back();
    }
}

LaneMask trace_mask(const ResidentWarp &resident, const WarpState &warp) {
    return resident.mask == full_mask(warp) ? 0 : resident.mask;
}

struct BlockBarrier {
    std::optional<std::size_t> pc;
    std::size_t arrivals{};

    void arrive(ResidentWarp &resident, const WarpState &warp) {
        if (pc && *pc != warp.pc) {
            throw std::runtime_error("block barrier deadlock: mismatched BAR instructions");
        }
        pc = warp.pc;
        ++arrivals;
        resident.waiting_at_barrier = true;
    }

    bool release(std::span<ResidentWarp> residents) {
        if (arrivals != residents.size()) {
            return false;
        }
        for (auto &resident : residents) {
            resident.waiting_at_barrier = false;
        }
        pc.reset();
        arrivals = 0;
        return true;
    }
};

struct Candidate {
    RegisterAccess access;
    Unit unit = Unit::control;
};

using UnitTimings = std::array<FlightTiming, 4>;

bool drains_warp(Unit unit) { return unit == Unit::control || unit == Unit::memory; }

std::size_t unit_index(Unit unit) { return static_cast<std::size_t>(unit); }

WarpReadiness readiness_for(const Candidate &candidate, const ResidentWarp &warp, bool halted,
                            const UnitTimings &units, std::uint64_t cycle) {
    if (halted) {
        return WarpReadiness::halted;
    }
    if (warp.waiting_at_barrier) {
        return WarpReadiness::barrier;
    }
    if (!warp.operations.empty() && warp.operations.back().effects.memory) {
        return WarpReadiness::memory;
    }
    if ((candidate.access.reads & warp.reserved).any()) {
        return WarpReadiness::raw;
    }
    if ((candidate.access.writes & warp.reserved).any()) {
        return WarpReadiness::waw;
    }
    if (!warp.operations.empty() &&
        (drains_warp(candidate.unit) || warp.operations.back().control ||
         (!warp.paths.empty() && warp.fetch_pc == warp.paths.back().join))) {
        return WarpReadiness::control;
    }
    if (!units[unit_index(candidate.unit)].completed(cycle)) {
        return candidate.unit == Unit::memory ? WarpReadiness::memory : WarpReadiness::structural;
    }
    return WarpReadiness::ready;
}

void count_stall(SchedulerStalls &stalls, WarpReadiness readiness) {
    switch (readiness) {
    case WarpReadiness::raw:
        ++stalls.raw;
        break;
    case WarpReadiness::waw:
        ++stalls.waw;
        break;
    case WarpReadiness::control:
        ++stalls.control;
        break;
    case WarpReadiness::structural:
        ++stalls.structural;
        break;
    case WarpReadiness::barrier:
        ++stalls.barrier;
        break;
    case WarpReadiness::memory:
        ++stalls.memory;
        break;
    default:
        break;
    }
}

std::optional<std::size_t> next_retirement(std::span<const ResidentWarp> residents,
                                           std::uint64_t cycle) {
    std::optional<std::size_t> oldest;
    for (std::size_t id = 0; id < residents.size(); ++id) {
        const auto &operations = residents[id].operations;
        if (!operations.empty() && operations.front().timing.completed(cycle) &&
            (!oldest || operations.front().timing.issued <
                            residents[*oldest].operations.front().timing.issued)) {
            oldest = id;
        }
    }
    return oldest;
}

void record_event(CycleResult &result, bool trace, CycleEvent event) {
    if (trace) {
        result.events.push_back(event);
    }
}

void validate_timing(const CycleOptions &options) {
    if (options.latency.alu == 0 || options.latency.multiply == 0 || options.latency.control == 0 ||
        options.cycle_limit == 0) {
        throw std::invalid_argument("execution latencies and cycle limit must be positive");
    }
}

} // namespace

CycleResult run_cycle(const isa::Program &program, WarpState &state, CycleOptions options) {
    if (state.lanes.empty() || state.lanes.size() > max_warp_lanes) {
        throw std::invalid_argument("M2 requires one to eight active lanes");
    }
    if (options.latency.alu == 0 || options.latency.multiply == 0 || options.latency.control == 0 ||
        options.cycle_limit == 0) {
        throw std::invalid_argument("M2 requires positive execution latencies and cycle limit");
    }

    const auto instructions = program.instructions();
    std::optional<PendingInstruction> pending;
    CycleResult result;
    const auto record = [&](CycleEventKind kind) {
        if (options.trace) {
            result.events.push_back({result.cycles - 1, state.pc, kind});
        }
    };

    while (!state.halted && result.cycles < options.cycle_limit) {
        ++result.cycles;
        if (pending) {
            --pending->cycles_remaining;
            if (pending->cycles_remaining > 0) {
                ++result.in_flight_stalls;
                continue;
            }

            record(CycleEventKind::retire);
            retire(*pending, state);
            ++result.retired;
            pending.reset();
        }

        if (state.halted) {
            break;
        }
        if (state.pc >= instructions.size()) {
            throw std::runtime_error("PC " + std::to_string(state.pc) + ": fetch outside program");
        }
        if (state.instructions_executed == std::numeric_limits<std::size_t>::max()) {
            throw std::runtime_error("architectural instruction count exhausted");
        }
        pending =
            issue(instructions[state.pc], state, options.latency, {state.pc, full_mask(state)});
        ++result.issued;
        record(CycleEventKind::issue);
    }

    if (!state.halted) {
        throw std::runtime_error("cycle limit exceeded at PC " + std::to_string(state.pc));
    }
    return result;
}

CycleResult run_sm(const isa::Program &program, std::span<WarpState> warps, CycleOptions options,
                   BlockMemory *memory) {
    if (warps.empty() || warps.size() > max_resident_warps) {
        throw std::invalid_argument("M3 requires one to eight resident warps");
    }
    validate_timing(options);
    WarpScheduler scheduler{options.scheduler.value_or(SchedulerPolicy::round_robin)};
    std::vector<ResidentWarp> residents(warps.size());
    for (std::size_t id = 0; id < warps.size(); ++id) {
        const auto &warp = warps[id];
        if (warp.lanes.empty() || warp.lanes.size() > max_warp_lanes) {
            throw std::invalid_argument("M3 requires one to eight active lanes per warp");
        }
        residents[id].fetch_pc = warp.pc;
        residents[id].mask = full_mask(warp);
    }

    const auto instructions = program.instructions();
    UnitTimings units{};
    BlockBarrier barrier;
    CycleResult result;
    std::optional<detail::MemoryTiming> memory_storage;
    auto *const timed_memory = memory == nullptr ? nullptr : &memory_storage.emplace(*memory);
    auto runnable = static_cast<std::size_t>(
        std::ranges::count_if(warps, [](const WarpState &warp) { return !warp.halted; }));
    std::array<Candidate, max_resident_warps> candidates{};
    std::array<WarpReadiness, max_resident_warps> readiness{};

    while (runnable > 0 && result.cycles < options.cycle_limit) {
        const auto cycle = result.cycles++;
        while (const auto oldest = next_retirement(residents, cycle)) {
            const auto id = *oldest;
            auto &resident = residents[id];
            const auto &operation = resident.operations.front();
            if (operation.effects.barrier) {
                barrier.arrive(resident, warps[id]);
            }
            record_event(
                result, options.trace,
                {cycle, warps[id].pc, CycleEventKind::retire, id, trace_mask(resident, warps[id])});
            if (operation.effects.memory && timed_memory != nullptr) {
                timed_memory->retire(*operation.effects.memory, warps[id]);
            }
            retire(operation.effects, warps[id]);
            if (operation.effects.split) {
                resident.paths.push_back(*operation.effects.split);
                resident.mask = operation.effects.taken;
            }
            if (operation.control) {
                resident.fetch_pc = warps[id].pc;
            }
            resident.reserved &= ~operation.writes;
            resident.operations.pop_front();
            ++result.retired;
            if (warps[id].halted) {
                --runnable;
            }
        }
        if (runnable == 0) {
            break;
        }
        if (barrier.release(residents)) {
            ++result.barrier_releases;
        }

        for (std::size_t id = 0; id < warps.size(); ++id) {
            advance_paths(residents[id], warps[id]);
            const auto pc = residents[id].fetch_pc;
            candidates[id] = pc < instructions.size()
                                 ? Candidate{register_access(instructions[pc]),
                                             execution_unit(instructions[pc].opcode)}
                                 : Candidate{};
            readiness[id] =
                readiness_for(candidates[id], residents[id], warps[id].halted, units, cycle);
            count_stall(result.scheduler_stalls, readiness[id]);
        }

        const auto selected = scheduler.select(std::span{readiness}.first(warps.size()));
        if (!selected) {
            if (barrier.arrivals != 0 && barrier.arrivals == runnable &&
                std::ranges::all_of(
                    residents, [](const ResidentWarp &warp) { return warp.operations.empty(); })) {
                throw std::runtime_error(
                    "block barrier deadlock: a participant halted without arriving");
            }
            ++result.scheduler_stalls.no_issue;
            continue;
        }
        const auto id = *selected;
        auto &resident = residents[id];
        const auto pc = resident.fetch_pc;
        if (pc >= instructions.size()) {
            throw std::runtime_error("warp " + std::to_string(id) + " PC " + std::to_string(pc) +
                                     ": fetch outside program");
        }
        if (resident.operations.size() >=
            std::numeric_limits<std::size_t>::max() - warps[id].instructions_executed) {
            throw std::runtime_error("architectural instruction count exhausted");
        }

        const auto &candidate = candidates[id];
        const auto &instruction = instructions[pc];
        PendingInstruction effects{0, pc + 1};
        if (candidate.unit == Unit::memory && timed_memory != nullptr) {
            const auto access =
                timed_memory->issue(instruction, warps[id], resident.mask, result.memory);
            effects.cycles_remaining = access.latency;
            effects.memory = access;
        } else {
            effects = issue(instruction, warps[id], options.latency, {pc, resident.mask, true});
        }
        validate_path(instruction, effects, resident);
        const FlightTiming timing{cycle, effects.cycles_remaining};
        const bool control = drains_warp(candidate.unit);
        resident.operations.push_back({timing, effects, candidate.access.writes, control});
        resident.reserved |= candidate.access.writes;
        units[unit_index(candidate.unit)] = timing;
        if (!control) {
            ++resident.fetch_pc;
        }
        ++result.issued;
        record_event(result, options.trace,
                     {cycle, pc, CycleEventKind::issue, id, trace_mask(resident, warps[id])});
    }
    if (runnable > 0) {
        throw std::runtime_error("cycle limit exceeded with unfinished resident warps");
    }
    return result;
}

} // namespace opensm
