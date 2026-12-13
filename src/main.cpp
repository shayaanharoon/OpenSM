#include "cycle_report.hpp"
#include "opensm/core/config.hpp"
#include "opensm/core/cycle.hpp"
#include "opensm/core/functional.hpp"
#include "opensm/isa/program.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

constexpr std::string_view usage =
    "Usage: opensm [--help | --version | run <program.osm> [--config <config.json>]\n"
    "              | simulate <program.osm> [--config <config.json>] [--trace] [--json]]\n";

enum class Mode : std::uint8_t { functional, timed };

struct Invocation {
    Mode mode;
    const char *program;
    const char *config{};
    bool trace{};
    bool json{};
};

std::optional<Invocation> parse_invocation(int argc, char *argv[]) {
    if (argc < 3) {
        return std::nullopt;
    }
    const std::string_view command = argv[1];
    if (command != "run" && command != "simulate") {
        return std::nullopt;
    }

    Invocation invocation{command == "run" ? Mode::functional : Mode::timed, argv[2]};
    for (int index = 3; index < argc; ++index) {
        const std::string_view option = argv[index];
        if (option == "--config" && invocation.config == nullptr && index + 1 < argc) {
            invocation.config = argv[++index];
        } else if (option == "--trace" && invocation.mode == Mode::timed && !invocation.trace) {
            invocation.trace = true;
        } else if (option == "--json" && invocation.mode == Mode::timed && !invocation.json) {
            invocation.json = true;
        } else {
            return std::nullopt;
        }
    }
    return invocation;
}

std::string read_file(const char *path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) {
        throw std::runtime_error("cannot open '" + std::string{path} + "'");
    }
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

void print_timing(const opensm::CycleResult &result, bool scheduled) {
    std::cout << "Simulated cycles: " << result.cycles << '\n'
              << "Issued warp instructions: " << result.issued << '\n'
              << "Retired warp instructions: " << result.retired << '\n';
    if (scheduled) {
        const auto &stalls = result.scheduler_stalls;
        std::cout << (result.blocks.empty() ? "No-issue cycles: " : "No-issue SM-cycles: ")
                  << stalls.no_issue << '\n'
                  << "RAW warp-cycles: " << stalls.raw << '\n'
                  << "WAW warp-cycles: " << stalls.waw << '\n'
                  << "Control warp-cycles: " << stalls.control << '\n'
                  << "Structural warp-cycles: " << stalls.structural << '\n';
        if (result.barrier_releases != 0 || stalls.barrier != 0) {
            std::cout << "Barrier warp-cycles: " << stalls.barrier << '\n'
                      << "Barrier releases: " << result.barrier_releases << '\n';
        }
    } else {
        std::cout << "In-flight stall cycles: " << result.in_flight_stalls << '\n';
    }
    for (const auto &event : result.events) {
        const std::string_view phase =
            event.kind == opensm::CycleEventKind::issue ? "issue" : "retire";
        std::cout << "cycle " << event.cycle << ' ' << phase;
        if (scheduled) {
            if (!result.blocks.empty()) {
                std::cout << " sm " << event.sm << " block " << event.block;
            }
            std::cout << " warp " << event.warp;
        }
        std::cout << " pc " << event.pc;
        if (event.partial_mask != 0) {
            std::cout << " mask " << event.partial_mask;
        }
        std::cout << '\n';
    }
}

void print_memory(const opensm::CycleResult &result) {
    const auto &memory = result.memory;
    std::cout << "Memory warp-cycles: " << result.scheduler_stalls.memory << '\n'
              << "Global instructions: " << memory.global_instructions << '\n'
              << "Global transactions: " << memory.global_transactions << '\n'
              << "L1 hits: " << memory.l1_hits << '\n'
              << "L1 misses: " << memory.l1_misses << '\n'
              << "L2 hits: " << memory.l2_hits << '\n'
              << "L2 misses: " << memory.l2_misses << '\n'
              << "DRAM read bytes: " << memory.dram_read_bytes << '\n'
              << "DRAM write bytes: " << memory.dram_write_bytes << '\n'
              << "Shared instructions: " << memory.shared_instructions << '\n'
              << "Shared conflict cycles: " << memory.shared_conflict_cycles << '\n';
}

std::vector<opensm::WarpState> make_warps(const opensm::CycleConfig &config) {
    std::vector<opensm::WarpState> warps(config.warps_per_block);
    for (auto &warp : warps) {
        warp.lanes.resize(config.launch.warp_size);
    }
    return warps;
}

void print_warps(std::span<const opensm::WarpState> warps) {
    for (std::size_t id = 0; id < warps.size(); ++id) {
        if (warps.size() > 1) {
            std::cout << "warp " << id << '\n';
        }
        const auto &lanes = warps[id].lanes;
        for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
            std::cout << "lane " << lane << " r0 = " << lanes[lane].registers[0] << '\n';
        }
    }
}

int execute_grid(const opensm::isa::Program &program, const opensm::CycleConfig &config,
                 bool json) {
    std::vector<opensm::GridBlock> blocks(config.block_count);
    for (auto &block : blocks) {
        block.warps = make_warps(config);
        if (config.memory) {
            block.shared.resize(4096);
        }
    }
    std::optional<opensm::GridMemory> storage;
    auto *const memory = config.memory.has_value()
                             ? &storage.emplace(opensm::GridMemory{
                                   std::vector<std::uint8_t>(opensm::cli_global_memory_bytes),
                                   config.memory.value_or(opensm::MemoryConfig{})})
                             : nullptr;
    const auto result = opensm::run_grid(
        program, blocks, {config.sm_count, config.resident_warps, config.timing}, memory);
    if (json) {
        std::cout << opensm::cycle_report(result, blocks) << '\n';
        return 0;
    }
    print_timing(result, true);
    if (memory != nullptr) {
        print_memory(result);
        std::cout << "Fabric warp-cycles: " << result.scheduler_stalls.fabric << '\n';
    }
    for (std::size_t id = 0; id < blocks.size(); ++id) {
        const auto &placement = result.blocks[id];
        std::cout << "block " << id << " sm " << placement.sm << " admitted " << placement.admitted
                  << " completed " << placement.completed << '\n';
        print_warps(blocks[id].warps);
    }
    return 0;
}

int execute(const Invocation &invocation) {
    opensm::CycleConfig config;
    if (invocation.config != nullptr) {
        const auto source = read_file(invocation.config);
        if (invocation.mode == Mode::timed) {
            config = opensm::parse_cycle_config(source);
        } else {
            config.launch = opensm::parse_functional_config(source);
        }
    }
    const auto program = opensm::isa::assemble(read_file(invocation.program));
    config.timing.trace = invocation.trace;
    if (config.sm_count > 1 || config.block_count > 1) {
        return execute_grid(program, config, invocation.json);
    }
    auto warps = make_warps(config);
    if (invocation.mode == Mode::timed) {
        const bool block_control = std::ranges::any_of(program.instructions(), [](const auto &ins) {
            const auto *branch = std::get_if<opensm::isa::ConditionalBranch>(&ins.operands);
            return ins.opcode == opensm::isa::Opcode::bar || (branch && branch->join);
        });
        const bool scheduled = warps.size() > 1 || config.timing.scheduler.has_value() ||
                               block_control || config.memory.has_value();
        std::optional<opensm::BlockMemory> memory;
        if (config.memory) {
            memory.emplace(
                opensm::BlockMemory{std::vector<std::uint8_t>(opensm::cli_global_memory_bytes),
                                    std::vector<std::uint8_t>(4096), *config.memory});
        }
        const auto result =
            scheduled ? opensm::run_sm(program, warps, config.timing, memory ? &*memory : nullptr)
                      : opensm::run_cycle(program, warps.front(), config.timing);
        if (invocation.json) {
            std::cout << opensm::cycle_report(result, warps, scheduled) << '\n';
            return 0;
        }
        print_timing(result, scheduled);
        if (memory) {
            print_memory(result);
        }
    } else {
        auto &warp = warps.front();
        warp.global_memory.resize(opensm::cli_global_memory_bytes);
        opensm::run_functional(program, warp);
        std::cout << "Executed warp instructions: " << warp.instructions_executed << '\n';
    }

    print_warps(warps);
    return 0;
}

} // namespace

// clang-tidy reports read_file's exception even though this boundary catches it.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char *argv[]) {
    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--help")) {
        std::cout << usage;
        return 0;
    }
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
        std::cout << "OpenSM " << OPENSM_VERSION << '\n';
        return 0;
    }
    if (const auto invocation = parse_invocation(argc, argv)) {
        try {
            return execute(*invocation);
        } catch (const std::exception &error) {
            std::cerr << "opensm: " << error.what() << '\n';
            return 1;
        }
    }

    std::cerr << usage;
    return 2;
}
