#include "timed_memory.hpp"

#include <algorithm>
#include <bit>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace opensm {

void validate_memory_config(const MemoryConfig &config) {
    if (config.line_bytes < 4 || config.line_bytes > 4096 ||
        !std::has_single_bit(config.line_bytes)) {
        throw std::invalid_argument("memory line_bytes must be a power of two from 4 to 4096");
    }
    if (config.l1_lines == 0 || config.l2_lines == 0 || config.l1_lines > 4096 ||
        config.l2_lines > 4096) {
        throw std::invalid_argument("memory cache line counts must be from 1 to 4096");
    }
    if (config.shared_banks == 0 || config.shared_banks > 64) {
        throw std::invalid_argument("memory shared_banks must be from 1 to 64");
    }
    if (config.l1_latency == 0 || config.l2_latency == 0 || config.dram_latency == 0 ||
        config.dram_bytes_per_cycle == 0 || config.shared_latency == 0) {
        throw std::invalid_argument("memory latencies and DRAM bandwidth must be positive");
    }
}

namespace detail {
namespace {

constexpr std::size_t word_bytes = 4;

[[noreturn]] void address_fault(const isa::Instruction &instruction, std::string_view reason) {
    throw std::runtime_error("line " + std::to_string(instruction.line) + ": " +
                             std::string{reason});
}

bool active(const MemoryAccess &access, std::size_t lane) {
    return (access.mask & (std::uint32_t{1} << lane)) != 0;
}

std::uint32_t load_word(std::span<const std::uint8_t> bytes) {
    std::uint32_t value{};
    for (auto byte = bytes.rbegin(); byte != bytes.rend(); ++byte) {
        value = (value << 8) | *byte;
    }
    return value;
}

void store_word(std::span<std::uint8_t> bytes, std::uint32_t word) {
    for (auto &byte : bytes) {
        byte = static_cast<std::uint8_t>(word & 0xffu);
        word >>= 8;
    }
}

bool contains(std::span<const std::optional<std::size_t>> tags, std::size_t line) {
    return tags[line % tags.size()] == line;
}

} // namespace

MemoryFabric::MemoryFabric(std::span<std::uint8_t> global, MemoryConfig config)
    : global_{global}, config_{config} {
    validate_memory_config(config_);
    l2_.resize(config_.l2_lines);
}

bool MemoryFabric::ready(std::uint64_t cycle) const { return cycle - issued_ >= latency_; }

MemoryTiming::MemoryTiming(MemoryFabric &fabric) : fabric_{fabric}, l1_(fabric.config_.l1_lines) {}

bool MemoryTiming::fabric_busy(std::uint64_t cycle) const { return !fabric_.ready(cycle); }

bool MemoryTiming::can_issue(std::uint64_t cycle, const isa::Instruction &instruction,
                             const WarpState &warp, std::uint32_t mask) const {
    using isa::Opcode;
    if (fabric_.ready(cycle) || instruction.opcode == Opcode::lds ||
        instruction.opcode == Opcode::sts) {
        return true;
    }
    if (instruction.opcode != Opcode::load) {
        return false;
    }

    // With the fabric busy, a LOAD can issue only if every active line hits in this SM's L1.
    const auto &operands = std::get<isa::Memory>(instruction.operands);
    for (std::size_t lane = 0; lane < warp.lanes.size(); ++lane) {
        if ((mask & (std::uint32_t{1} << lane)) == 0) {
            continue;
        }
        const auto address =
            static_cast<std::int64_t>(warp.lanes[lane].registers[operands.base]) + operands.offset;
        if (address < 0 || address > std::numeric_limits<std::uint32_t>::max() ||
            !contains(l1_, static_cast<std::size_t>(address) / fabric_.config_.line_bytes)) {
            return false;
        }
    }
    return true;
}

void MemoryTiming::reserve(const MemoryAccess &access, std::uint64_t cycle) {
    if (access.uses_fabric) {
        fabric_.issued_ = cycle;
        fabric_.latency_ = access.latency;
    }
}

MemoryAccess MemoryTiming::issue(const isa::Instruction &instruction, const WarpState &warp,
                                 std::uint32_t mask, std::span<const std::uint8_t> shared,
                                 MemoryStats &stats) {
    using isa::Opcode;
    const auto [reg, base, offset] = std::get<isa::Memory>(instruction.operands);
    MemoryAccess access;
    access.reg = reg;
    access.mask = mask;
    access.shared = instruction.opcode == Opcode::lds || instruction.opcode == Opcode::sts;
    access.store = instruction.opcode == Opcode::store || instruction.opcode == Opcode::sts;
    const std::span<const std::uint8_t> bytes = access.shared ? shared : fabric_.global_;
    std::set<std::size_t> store_addresses;
    for (std::size_t lane = 0; lane < warp.lanes.size(); ++lane) {
        if (!active(access, lane)) {
            continue;
        }
        const auto &registers = warp.lanes[lane].registers;
        const auto address = static_cast<std::int64_t>(registers[base]) + offset;
        if (address < 0 || address > std::numeric_limits<std::uint32_t>::max()) {
            address_fault(instruction, "effective address outside the 32-bit address space");
        }
        const auto start = static_cast<std::size_t>(address);
        if (start % word_bytes != 0) {
            address_fault(instruction, "misaligned word access");
        }
        if (start >= bytes.size() || bytes.size() - start < word_bytes) {
            address_fault(instruction, "word access outside allocated memory");
        }
        if (access.store && !store_addresses.insert(start).second) {
            address_fault(instruction, "multiple active lanes store to the same word");
        }
        access.addresses[lane] = start;
        access.values[lane] =
            access.store ? registers[reg] : load_word(bytes.subspan(start, word_bytes));
    }
    access.latency = service(access, stats);
    return access;
}

void MemoryTiming::retire(const MemoryAccess &access, WarpState &warp,
                          std::span<std::uint8_t> shared) {
    auto bytes = access.shared ? shared : fabric_.global_;
    for (std::size_t lane = 0; lane < warp.lanes.size(); ++lane) {
        if (!active(access, lane)) {
            continue;
        }
        if (access.store) {
            store_word(bytes.subspan(access.addresses[lane], word_bytes), access.values[lane]);
        } else {
            warp.lanes[lane].registers[access.reg] = access.values[lane];
        }
    }
}

std::uint64_t MemoryTiming::service(MemoryAccess &access, MemoryStats &stats) {
    const auto &config = fabric_.config_;
    if (access.shared) {
        ++stats.shared_instructions;
        std::array<std::uint32_t, 64> bank_requests{};
        std::set<std::size_t> words;
        for (std::size_t lane = 0; lane < access.addresses.size(); ++lane) {
            if (active(access, lane) && words.insert(access.addresses[lane]).second) {
                const auto word = access.addresses[lane] / word_bytes;
                ++bank_requests[word % config.shared_banks];
            }
        }
        const auto conflicts = *std::ranges::max_element(bank_requests) - 1u;
        stats.shared_conflict_cycles += conflicts;
        return std::uint64_t{config.shared_latency} + conflicts;
    }

    ++stats.global_instructions;
    std::map<std::size_t, std::uint32_t> lines;
    for (std::size_t lane = 0; lane < access.addresses.size(); ++lane) {
        if (active(access, lane)) {
            lines[access.addresses[lane] / config.line_bytes] += word_bytes;
        }
    }
    std::uint64_t latency{};
    for (const auto &[line, covered_bytes] : lines) {
        ++stats.global_transactions;
        latency += config.l1_latency;
        const bool l1_hit = contains(l1_, line);
        ++(l1_hit ? stats.l1_hits : stats.l1_misses);
        if (l1_hit && !access.store) {
            continue;
        }
        access.uses_fabric = true;
        latency += config.l2_latency;
        const bool l2_hit = contains(fabric_.l2_, line);
        ++(l2_hit ? stats.l2_hits : stats.l2_misses);
        if (!l2_hit || access.store) {
            const auto bytes = access.store ? covered_bytes : config.line_bytes;
            (access.store ? stats.dram_write_bytes : stats.dram_read_bytes) += bytes;
            latency += std::uint64_t{config.dram_latency} +
                       (std::uint64_t{bytes} + config.dram_bytes_per_cycle - 1u) /
                           config.dram_bytes_per_cycle;
        }
        if (!access.store) {
            l1_[line % l1_.size()] = line;
            fabric_.l2_[line % fabric_.l2_.size()] = line;
        }
    }
    return latency;
}

} // namespace detail
} // namespace opensm
