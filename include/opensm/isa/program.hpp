#ifndef OPENSM_ISA_PROGRAM_HPP
#define OPENSM_ISA_PROGRAM_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <variant>
#include <vector>

namespace opensm::isa {

inline constexpr std::size_t register_count = 32;
inline constexpr std::size_t predicate_count = 8;

enum class Opcode : std::uint8_t {
    add,
    sub,
    mul,
    bit_and,
    bit_or,
    bit_xor,
    shl,
    shr,
    mov,
    movi,
    laneid,
    warpid,
    blockid,
    cmp,
    load,
    store,
    lds,
    sts,
    bra,
    br,
    bar,
    halt
};

struct Binary {
    std::size_t destination, left, right;
};
struct Move {
    std::size_t destination, source;
};
struct Immediate {
    std::size_t destination;
    std::uint32_t value;
};
struct Identifier {
    std::size_t destination;
};
using LaneId = Identifier;

struct Compare {
    std::size_t predicate, left, right;
};
struct Memory {
    std::size_t reg, base;
    std::int32_t offset;
};
struct Branch {
    std::size_t target;
};
struct ConditionalBranch {
    std::size_t predicate, target;
    std::optional<std::size_t> join{};
};

using Operands = std::variant<std::monostate, Binary, Move, Immediate, Identifier, Compare, Memory,
                              Branch, ConditionalBranch>;

struct Instruction {
    Opcode opcode;
    std::size_t line;
    Operands operands;
};

class Program {
  public:
    [[nodiscard]] std::span<const Instruction> instructions() const { return instructions_; }

  private:
    friend Program assemble(std::string_view source);
    explicit Program(std::vector<Instruction> instructions);

    std::vector<Instruction> instructions_;
};

[[nodiscard]] Program assemble(std::string_view source);

} // namespace opensm::isa

#endif
