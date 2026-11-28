#pragma once
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "rv/mem/memory.hpp"
#include "rv/sim/functional_sim.hpp"

namespace rv::sim {
    enum class Mode : uint8_t { Functional, Pipeline };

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
        bool forwarding = true;  // --no-forwarding; valid only with --mode pipeline
        std::string predictor = "bht";  // --predictor not-taken|bht; pipeline mode only
    };

    /**
     * Parses the arguments after the program name. Numbers are decimal or
     * 0x-prefixed hex, strictly validated (no sign, no trailing characters,
     * no overflow, non-zero); --memory-size is at most 4 GiB. Exactly one
     * program path is required unless --help or --version is given.
     */
    CliOptions parse_cli(const std::vector<std::string>& arguments);

    /**
     * Parses the arguments, loads the program and runs it. Returns the process
     * exit status: the guest's exit code & 0xFF on Exit; 1 for any other stop
     * (trap, fault, instruction limit); 2 for usage and load errors. Help and
     * version text go to out; diagnostics go to err, keeping out free for
     * future guest output. In pipeline mode the stop line also reports the
     * cycle count and CPI ("N/A" when no instruction retired).
     */
    int run_cli(const std::vector<std::string>& arguments, std::ostream& out, std::ostream& err);
}
