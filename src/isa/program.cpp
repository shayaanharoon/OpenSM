#include "opensm/isa/program.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace opensm::isa {
namespace {

using namespace std::string_view_literals;

[[noreturn]] void invalid(std::size_t line, std::string_view message) {
    throw std::runtime_error("line " + std::to_string(line) + ": " + std::string{message});
}

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

bool identifier(std::string_view text) {
    const auto letter = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    };
    return !text.empty() && letter(text.front()) &&
           std::ranges::all_of(text.substr(1),
                               [&](char c) { return letter(c) || (c >= '0' && c <= '9'); });
}

enum class Radix : std::uint8_t { decimal = 10, hexadecimal = 16 };
enum class RegisterKind : std::uint8_t { integer, predicate };

std::uint32_t number(std::string_view text, std::size_t line, Radix radix = Radix::decimal) {
    if (text.empty()) {
        invalid(line, "expected an unsigned integer");
    }
    std::uint32_t value{};
    const auto *first = text.data();
    const auto *end = first + text.size();
    const auto [parsed, error] = std::from_chars(first, end, value, static_cast<int>(radix));
    if (error != std::errc{} || parsed != end) {
        invalid(line, "invalid or out-of-range unsigned integer");
    }
    return value;
}

std::size_t reg_index(std::string_view token, RegisterKind kind, std::size_t line) {
    const bool is_integer = kind == RegisterKind::integer;
    if (token.empty() || token.front() != (is_integer ? 'r' : 'p')) {
        invalid(line, is_integer ? "expected an integer register" : "expected a predicate");
    }
    const auto index = number(token.substr(1), line);
    if (index >= (is_integer ? register_count : predicate_count)) {
        invalid(line, "register index out of range");
    }
    return index;
}

std::uint32_t immediate(std::string_view token, std::size_t line) {
    if (token.starts_with("0x") || token.starts_with("0X")) {
        return number(token.substr(2), line, Radix::hexadecimal);
    }
    return number(token, line);
}

Memory memory_operand(std::size_t reg, std::string_view text, std::size_t line) {
    if (!text.starts_with('[') || !text.ends_with(']')) {
        invalid(line, "expected a bracketed address");
    }
    text = trim(text.substr(1, text.size() - 2));
    const auto sign = text.find_first_of("+-");
    const auto base = reg_index(trim(text.substr(0, sign)), RegisterKind::integer, line);
    if (sign == std::string_view::npos) {
        return {reg, base, 0};
    }

    const auto magnitude = number(trim(text.substr(sign + 1)), line);
    const auto signed_magnitude = static_cast<std::int64_t>(magnitude);
    const auto offset = text[sign] == '-' ? -signed_magnitude : signed_magnitude;
    if (offset < std::numeric_limits<std::int32_t>::min() ||
        offset > std::numeric_limits<std::int32_t>::max()) {
        invalid(line, "address offset out of range");
    }
    return {reg, base, static_cast<std::int32_t>(offset)};
}

struct Mnemonic {
    std::string_view name;
    Opcode opcode;
    std::size_t operand_count;
};

constexpr std::array mnemonics{
    Mnemonic{"ADD"sv, Opcode::add, 3},       Mnemonic{"SUB"sv, Opcode::sub, 3},
    Mnemonic{"MUL"sv, Opcode::mul, 3},       Mnemonic{"AND"sv, Opcode::bit_and, 3},
    Mnemonic{"OR"sv, Opcode::bit_or, 3},     Mnemonic{"XOR"sv, Opcode::bit_xor, 3},
    Mnemonic{"SHL"sv, Opcode::shl, 3},       Mnemonic{"SHR"sv, Opcode::shr, 3},
    Mnemonic{"MOV"sv, Opcode::mov, 2},       Mnemonic{"MOVI"sv, Opcode::movi, 2},
    Mnemonic{"CMP"sv, Opcode::cmp, 3},       Mnemonic{"LOAD"sv, Opcode::load, 2},
    Mnemonic{"STORE"sv, Opcode::store, 2},   Mnemonic{"LDS"sv, Opcode::lds, 2},
    Mnemonic{"STS"sv, Opcode::sts, 2},       Mnemonic{"BRA"sv, Opcode::bra, 1},
    Mnemonic{"BR"sv, Opcode::br, 2},         Mnemonic{"BAR"sv, Opcode::bar, 0},
    Mnemonic{"HALT"sv, Opcode::halt, 0},     Mnemonic{"LANEID"sv, Opcode::laneid, 1},
    Mnemonic{"WARPID"sv, Opcode::warpid, 1}, Mnemonic{"BLOCKID"sv, Opcode::blockid, 1},
};

struct BranchLabels {
    std::string_view target;
    std::string_view join;
};

struct UnresolvedBranch {
    std::size_t index;
    BranchLabels labels;
};

Instruction decode(std::string_view statement, std::size_t line, BranchLabels &branch_labels) {
    const auto split = statement.find_first_of(" \t");
    const auto name = statement.substr(0, split);
    const auto mnemonic = std::ranges::find(mnemonics, name, &Mnemonic::name);
    if (mnemonic == mnemonics.end()) {
        invalid(line, "unknown mnemonic '" + std::string{name} + "'");
    }

    auto trailing = split == std::string_view::npos ? std::string_view{} : statement.substr(split);
    std::array<std::string_view, 3> operands{};
    const auto operand_count =
        mnemonic->opcode == Opcode::br && std::ranges::count(trailing, ',') == 2
            ? 3u
            : mnemonic->operand_count;
    for (std::size_t i = 0; i < operand_count; ++i) {
        const auto comma = trailing.find(',');
        const bool is_last = i + 1 == operand_count;
        operands[i] = trim(trailing.substr(0, comma));
        if (operands[i].empty() || is_last != (comma == std::string_view::npos)) {
            invalid(line, "incorrect operand count or missing comma");
        }
        trailing =
            comma == std::string_view::npos ? std::string_view{} : trailing.substr(comma + 1);
    }
    if (!trim(trailing).empty()) {
        invalid(line, "unexpected operands");
    }

    const auto reg = [&](std::size_t i) {
        return reg_index(operands[i], RegisterKind::integer, line);
    };
    const auto pred = [&] { return reg_index(operands[0], RegisterKind::predicate, line); };
    const auto checked_label = [&](std::string_view label) {
        if (!identifier(label)) {
            invalid(line, "invalid branch label");
        }
        return label;
    };

    const auto opcode = mnemonic->opcode;
    switch (opcode) {
    case Opcode::add:
    case Opcode::sub:
    case Opcode::mul:
    case Opcode::bit_and:
    case Opcode::bit_or:
    case Opcode::bit_xor:
    case Opcode::shl:
    case Opcode::shr:
        return {opcode, line, Binary{reg(0), reg(1), reg(2)}};
    case Opcode::mov:
        return {opcode, line, Move{reg(0), reg(1)}};
    case Opcode::movi:
        return {opcode, line, Immediate{reg(0), immediate(operands[1], line)}};
    case Opcode::laneid:
    case Opcode::warpid:
    case Opcode::blockid:
        return {opcode, line, Identifier{reg(0)}};
    case Opcode::cmp:
        return {opcode, line, Compare{pred(), reg(1), reg(2)}};
    case Opcode::load:
    case Opcode::lds:
        return {opcode, line, memory_operand(reg(0), operands[1], line)};
    case Opcode::store:
    case Opcode::sts:
        return {opcode, line, memory_operand(reg(1), operands[0], line)};
    case Opcode::bra:
        branch_labels.target = checked_label(operands[0]);
        return {opcode, line, Branch{0}};
    case Opcode::br:
        branch_labels.target = checked_label(operands[1]);
        if (operand_count == 3) {
            branch_labels.join = checked_label(operands[2]);
        }
        return {opcode, line, ConditionalBranch{pred(), 0}};
    case Opcode::bar:
    case Opcode::halt:
        return {opcode, line, std::monostate{}};
    }

    throw std::logic_error("unhandled opcode");
}

} // namespace

Program::Program(std::vector<Instruction> instructions) : instructions_{std::move(instructions)} {}

Program assemble(std::string_view source) {
    std::map<std::string_view, std::size_t> labels;
    std::vector<Instruction> instructions;
    std::vector<UnresolvedBranch> unresolved;

    for (std::size_t line = 1; !source.empty(); ++line) {
        const auto newline = source.find('\n');
        auto statement = source.substr(0, newline);
        source =
            newline == std::string_view::npos ? std::string_view{} : source.substr(newline + 1);
        statement = trim(statement.substr(0, statement.find('#')));
        const auto colon = statement.find(':');
        if (colon != std::string_view::npos) {
            const auto label = trim(statement.substr(0, colon));
            if (!identifier(label) || !labels.emplace(label, instructions.size()).second) {
                invalid(line, "invalid or duplicate label");
            }
            statement = trim(statement.substr(colon + 1));
        }
        if (!statement.empty()) {
            BranchLabels branch_labels;
            instructions.push_back(decode(statement, line, branch_labels));
            if (!branch_labels.target.empty()) {
                unresolved.push_back({instructions.size() - 1, branch_labels});
            }
        }
    }

    if (instructions.empty()) {
        invalid(1, "empty program");
    }
    for (const auto &[index, branch_labels] : unresolved) {
        auto &instruction = instructions[index];
        const auto resolve = [&](std::string_view label) {
            const auto target = labels.find(label);
            if (target == labels.end() || target->second == instructions.size()) {
                invalid(instruction.line,
                        "branch label does not name an instruction: '" + std::string{label} + "'");
            }
            return target->second;
        };
        const auto target = resolve(branch_labels.target);
        if (auto *branch = std::get_if<Branch>(&instruction.operands)) {
            branch->target = target;
        } else {
            auto &conditional = std::get<ConditionalBranch>(instruction.operands);
            conditional.target = target;
            if (!branch_labels.join.empty()) {
                const auto join = resolve(branch_labels.join);
                if (target <= index || join < target) {
                    invalid(instruction.line, "annotated BR requires branch PC < target <= join");
                }
                conditional.join = join;
            }
        }
    }
    return Program{std::move(instructions)};
}

} // namespace opensm::isa
