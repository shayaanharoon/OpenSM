#include "opensm/core/functional.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>

namespace opensm {
namespace {

using isa::Opcode;

[[noreturn]] void fault(const isa::Instruction &instruction, std::string_view message) {
    throw std::runtime_error("line " + std::to_string(instruction.line) + ": " +
                             std::string{message});
}

std::uint32_t binary_result(Opcode opcode, std::uint32_t left, std::uint32_t right) {
    switch (opcode) {
    case Opcode::add:
        return left + right;
    case Opcode::sub:
        return left - right;
    case Opcode::mul:
        return static_cast<std::uint32_t>(static_cast<std::uint64_t>(left) * right);
    case Opcode::bit_and:
        return left & right;
    case Opcode::bit_or:
        return left | right;
    case Opcode::bit_xor:
        return left ^ right;
    case Opcode::shl:
        return left << (right & 31u);
    case Opcode::shr:
        return left >> (right & 31u);
    default:
        throw std::logic_error("expected an integer binary operation");
    }
}

std::uint32_t read_word(std::span<const std::uint8_t> bytes) {
    std::uint32_t value{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        value |= static_cast<std::uint32_t>(bytes[i]) << (8 * i);
    }
    return value;
}

void write_word(std::span<std::uint8_t> bytes, std::uint32_t value) {
    for (auto &byte : bytes) {
        byte = static_cast<std::uint8_t>(value);
        value >>= 8;
    }
}

void execute_memory(const isa::Instruction &instruction, const isa::Memory &operands,
                    WarpState &state) {
    constexpr std::size_t word_size = 4;
    const bool is_store = instruction.opcode == Opcode::store;
    std::array<std::size_t, max_functional_lanes> addresses{};

    // Check all lanes first so a fault cannot leave a partially executed instruction.
    for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
        const auto base = state.lanes[lane].registers[operands.base];
        const auto address = static_cast<std::int64_t>(base) + operands.offset;
        if (address < 0 || address > std::numeric_limits<std::uint32_t>::max()) {
            fault(instruction, "effective address outside the 32-bit address space");
        }
        const auto start = static_cast<std::size_t>(address);
        if (start % word_size != 0) {
            fault(instruction, "misaligned word access");
        }
        if (start >= state.global_memory.size() || state.global_memory.size() - start < word_size) {
            fault(instruction, "word access outside allocated global memory");
        }
        const auto previous = std::span{addresses}.first(lane);
        if (is_store && std::ranges::find(previous, start) != previous.end()) {
            fault(instruction, "multiple lanes store to the same word");
        }
        addresses[lane] = start;
    }

    for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
        auto bytes = std::span{state.global_memory}.subspan(addresses[lane], word_size);
        auto &reg = state.lanes[lane].registers[operands.reg];
        if (is_store) {
            write_word(bytes, reg);
        } else {
            reg = read_word(bytes);
        }
    }
}

void execute_instruction(const isa::Instruction &instruction, WarpState &state) {
    auto next_pc = state.pc + 1;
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
        for (auto &lane : state.lanes) {
            lane.registers[destination] =
                binary_result(instruction.opcode, lane.registers[left], lane.registers[right]);
        }
        break;
    }
    case Opcode::mov: {
        const auto [destination, source] = std::get<isa::Move>(instruction.operands);
        for (auto &lane : state.lanes) {
            lane.registers[destination] = lane.registers[source];
        }
        break;
    }
    case Opcode::movi: {
        const auto [destination, value] = std::get<isa::Immediate>(instruction.operands);
        for (auto &lane : state.lanes) {
            lane.registers[destination] = value;
        }
        break;
    }
    case Opcode::laneid:
    case Opcode::warpid:
    case Opcode::blockid: {
        const auto destination = std::get<isa::Identifier>(instruction.operands).destination;
        for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
            state.lanes[lane].registers[destination] =
                instruction.opcode == Opcode::laneid ? static_cast<std::uint32_t>(lane) : 0u;
        }
        break;
    }
    case Opcode::cmp: {
        const auto [predicate, left, right] = std::get<isa::Compare>(instruction.operands);
        for (auto &lane : state.lanes) {
            lane.predicates[predicate] = lane.registers[left] == lane.registers[right];
        }
        break;
    }
    case Opcode::load:
    case Opcode::store:
        execute_memory(instruction, std::get<isa::Memory>(instruction.operands), state);
        break;
    case Opcode::bra:
        next_pc = std::get<isa::Branch>(instruction.operands).target;
        break;
    case Opcode::br: {
        const auto &branch = std::get<isa::ConditionalBranch>(instruction.operands);
        const bool taken = state.lanes.front().predicates[branch.predicate];
        if (std::ranges::any_of(state.lanes, [&](const auto &lane) {
                return lane.predicates[branch.predicate] != taken;
            })) {
            fault(instruction, "divergent branches are unsupported in M1");
        }
        if (taken) {
            next_pc = branch.target;
        }
        break;
    }
    case Opcode::lds:
    case Opcode::sts:
        fault(instruction, "shared memory requires timed memory execution");
    case Opcode::bar:
        fault(instruction, "BAR is unsupported in M1");
    case Opcode::halt:
        state.halted = true;
        next_pc = state.pc;
        break;
    }

    state.pc = next_pc;
    ++state.instructions_executed;
}

} // namespace

void run_functional(const isa::Program &program, WarpState &state, std::size_t instruction_limit) {
    if (state.lanes.empty() || state.lanes.size() > max_functional_lanes) {
        throw std::invalid_argument("M1 requires one to eight active lanes");
    }
    const auto instructions = program.instructions();
    while (!state.halted) {
        if (state.pc >= instructions.size()) {
            throw std::runtime_error("PC " + std::to_string(state.pc) + ": fetch outside program");
        }
        const auto &instruction = instructions[state.pc];
        if (state.instructions_executed >= instruction_limit) {
            fault(instruction, "functional instruction limit exceeded");
        }
        execute_instruction(instruction, state);
    }
}

} // namespace opensm
