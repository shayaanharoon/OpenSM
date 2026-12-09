#include "opensm/core/config.hpp"
#include "opensm/core/cycle.hpp"
#include "opensm/core/functional.hpp"
#include "opensm/isa/program.hpp"

#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view usage =
    "Usage: opensm [--help | --version | run <program.osm> [--config <config.json>]\n"
    "              | simulate <program.osm> [--config <config.json>] [--trace]]\n";

enum class Mode : std::uint8_t { functional, timed };

struct Invocation {
    Mode mode;
    const char *program;
    const char *config{};
    bool trace{};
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
        std::cout << "No-issue cycles: " << stalls.no_issue << '\n'
                  << "RAW warp-cycles: " << stalls.raw << '\n'
                  << "WAW warp-cycles: " << stalls.waw << '\n'
                  << "Control warp-cycles: " << stalls.control << '\n'
                  << "Structural warp-cycles: " << stalls.structural << '\n';
    } else {
        std::cout << "In-flight stall cycles: " << result.in_flight_stalls << '\n';
    }
    for (const auto &event : result.events) {
        const std::string_view phase =
            event.kind == opensm::CycleEventKind::issue ? "issue" : "retire";
        std::cout << "cycle " << event.cycle << ' ' << phase;
        if (scheduled) {
            std::cout << " warp " << event.warp;
        }
        std::cout << " pc " << event.pc << '\n';
    }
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
    std::vector<opensm::WarpState> warps(config.resident_warps);
    for (auto &warp : warps) {
        warp.lanes.resize(config.launch.warp_size);
    }
    if (invocation.mode == Mode::timed) {
        config.timing.trace = invocation.trace;
        const bool scheduled = warps.size() > 1 || config.timing.scheduler.has_value();
        const auto result = scheduled ? opensm::run_sm(program, warps, config.timing)
                                      : opensm::run_cycle(program, warps.front(), config.timing);
        print_timing(result, scheduled);
    } else {
        auto &warp = warps.front();
        warp.global_memory.resize(opensm::cli_global_memory_bytes);
        opensm::run_functional(program, warp);
        std::cout << "Executed warp instructions: " << warp.instructions_executed << '\n';
    }

    for (std::size_t id = 0; id < warps.size(); ++id) {
        if (warps.size() > 1) {
            std::cout << "warp " << id << '\n';
        }
        const auto &lanes = warps[id].lanes;
        for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
            std::cout << "lane " << lane << " r0 = " << lanes[lane].registers[0] << '\n';
        }
    }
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
