#include "opensm/core/config.hpp"
#include "opensm/core/functional.hpp"
#include "opensm/isa/program.hpp"

#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view usage =
    "Usage: opensm [--help | --version | run <program.osm> [--config <config.json>]]\n";

std::string read_file(const char *path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) {
        throw std::runtime_error("cannot open '" + std::string{path} + "'");
    }
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

int run(const char *program_path, opensm::FunctionalConfig config) {
    const auto program = opensm::isa::assemble(read_file(program_path));
    opensm::WarpState state{std::vector<opensm::LaneState>(config.warp_size),
                            std::vector<std::uint8_t>(opensm::cli_global_memory_bytes)};
    opensm::run_functional(program, state);

    std::cout << "Executed warp instructions: " << state.instructions_executed << '\n';
    for (std::size_t lane = 0; lane < state.lanes.size(); ++lane) {
        std::cout << "lane " << lane << " r0 = " << state.lanes[lane].registers[0] << '\n';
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
    if ((argc == 3 || (argc == 5 && std::string_view{argv[3]} == "--config")) &&
        std::string_view{argv[1]} == "run") {
        try {
            const auto config = argc == 5 ? opensm::parse_functional_config(read_file(argv[4]))
                                          : opensm::FunctionalConfig{};
            return run(argv[2], config);
        } catch (const std::exception &error) {
            std::cerr << "opensm: " << error.what() << '\n';
            return 1;
        }
    }

    std::cerr << usage;
    return 2;
}
