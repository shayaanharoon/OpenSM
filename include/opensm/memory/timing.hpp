#ifndef OPENSM_MEMORY_TIMING_HPP
#define OPENSM_MEMORY_TIMING_HPP

#include <cstdint>
#include <vector>

namespace opensm {

struct MemoryConfig {
    std::uint32_t line_bytes = 32;
    std::uint32_t l1_lines = 32;
    std::uint32_t l2_lines = 128;
    std::uint32_t l1_latency = 2;
    std::uint32_t l2_latency = 8;
    std::uint32_t dram_latency = 40;
    std::uint32_t dram_bytes_per_cycle = 16;
    std::uint32_t shared_banks = 8;
    std::uint32_t shared_latency = 1;
};

struct BlockMemory {
    std::vector<std::uint8_t> global;
    std::vector<std::uint8_t> shared;
    MemoryConfig config{};
};

struct GridMemory {
    std::vector<std::uint8_t> global;
    MemoryConfig config{};
};

struct MemoryStats {
    std::uint64_t global_instructions{};
    std::uint64_t global_transactions{};
    std::uint64_t l1_hits{};
    std::uint64_t l1_misses{};
    std::uint64_t l2_hits{};
    std::uint64_t l2_misses{};
    std::uint64_t dram_read_bytes{};
    std::uint64_t dram_write_bytes{};
    std::uint64_t shared_instructions{};
    std::uint64_t shared_conflict_cycles{};
    bool operator==(const MemoryStats &) const = default;
};

void validate_memory_config(const MemoryConfig &config);

} // namespace opensm

#endif
