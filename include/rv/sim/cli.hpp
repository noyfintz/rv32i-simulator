#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "rv/mem/memory.hpp"
#include "rv/sim/functional_sim.hpp"

namespace rv::sim {
    enum class Mode : uint8_t { Functional };

    // Invalid command line. The CLI reports it and exits with status 2.
    class UsageError : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    struct CliOptions {
        Mode mode = Mode::Functional;
        uint64_t max_instructions = FunctionalSim::DEFAULT_INSTRUCTION_LIMIT;
        std::size_t memory_size = mem::Memory::DEFAULT_SIZE;
        std::string program_path;
        bool show_help = false;
        bool show_version = false;
    };

    /**
     * Parses the arguments after the program name. Numbers are decimal or
     * 0x-prefixed hex, strictly validated (no sign, no trailing characters,
     * no overflow, non-zero); --memory-size is at most 4 GiB. Exactly one
     * program path is required unless --help or --version is given.
     */
    CliOptions parse_cli(const std::vector<std::string>& arguments);
}
