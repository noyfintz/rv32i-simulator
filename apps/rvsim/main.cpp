#include <iostream>
#include <string>
#include <vector>

#include "rv/sim/cli.hpp"

int main(int argc, char* argv[]) {
    const std::vector<std::string> arguments(argv + 1, argv + argc);
    return rv::sim::run_cli(arguments, std::cout, std::cerr);
}
