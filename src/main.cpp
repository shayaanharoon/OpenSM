#include <iostream>
#include <string_view>

int main(int argc, char *argv[]) {
    constexpr std::string_view usage = "Usage: opensm [--help | --version]\n";

    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--help")) {
        std::cout << usage;
        return 0;
    }
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
        std::cout << "OpenSM " << OPENSM_VERSION << '\n';
        return 0;
    }

    std::cerr << usage;
    return 2;
}
