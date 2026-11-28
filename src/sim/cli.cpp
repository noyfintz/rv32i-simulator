#include "rv/sim/cli.hpp"

#include <cstdio>
#include <limits>

#include "rv/io/loader.hpp"
#include "rv/predict/branch_predictor.hpp"
#include "rv/sim/pipeline_sim.hpp"
#include "rv/version.hpp"

namespace rv::sim {
    namespace {
        constexpr uint64_t MAX_MEMORY_SIZE = uint64_t{1} << 32;

        // A guest may also exit with 1; the stderr line disambiguates.
        constexpr int EXIT_STATUS_ABNORMAL_STOP = 1;
        constexpr int EXIT_STATUS_USAGE_OR_LOAD_ERROR = 2;

        constexpr const char* USAGE =
            "usage: rv32i_simulator [options] <program.bin>\n"
            "\n"
            "Runs a flat RV32I binary loaded at address 0 (ELF is not supported).\n"
            "\n"
            "options:\n"
            "  --mode MODE             functional or pipeline (default: functional)\n"
            "  --no-forwarding         pipeline without operand forwarding (the baseline)\n"
            "  --predictor NAME        pipeline branch predictor: bht or not-taken (default: bht)\n"
            "  --max-instructions N    instruction limit (default: 100000000)\n"
            "  --memory-size BYTES     guest memory size, at most 4 GiB (default: 1048576)\n"
            "  --help                  print this help\n"
            "  --version               print the version\n"
            "\n"
            "Numbers are decimal or 0x-prefixed hex.\n"
            "Exit status: the guest's exit code & 0xFF; 1 if the program stopped\n"
            "abnormally (trap, fault, instruction limit); 2 for usage or load errors.\n";

        // Cycles per retired instruction; undefined when nothing retired.
        std::string format_cpi(const uint64_t cycles, const uint64_t instructions_retired) {
            if (instructions_retired == 0) {
                return "N/A";
            }
            char text[32];
            std::snprintf(text, sizeof(text), "%.2f",
                          static_cast<double>(cycles) / static_cast<double>(instructions_retired));
            return text;
        }

        // Next-PC prediction accuracy over retired instructions of one kind.
        std::string format_accuracy(const uint64_t predicted, const uint64_t mispredicted) {
            if (predicted == 0) {
                return "N/A";
            }
            char text[32];
            std::snprintf(text, sizeof(text), "%.2f%%",
                          100.0 * static_cast<double>(predicted - mispredicted) /
                              static_cast<double>(predicted));
            return text;
        }

        int digit_value(const char character, const uint32_t base) {
            int value = -1;
            if (character >= '0' && character <= '9') {
                value = character - '0';
            } else if (character >= 'a' && character <= 'f') {
                value = character - 'a' + 10;
            } else if (character >= 'A' && character <= 'F') {
                value = character - 'A' + 10;
            }
            return (value >= 0 && static_cast<uint32_t>(value) < base) ? value : -1;
        }

        // Hand-written rather than std::stoull, which accepts signs, leading
        // whitespace and trailing characters.
        uint64_t parse_positive_number(const std::string& option, const std::string& text) {
            const bool is_hex =
                text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
            const uint32_t base = is_hex ? 16 : 10;
            const std::size_t first_digit = is_hex ? 2 : 0;
            if (text.size() == first_digit) {
                throw UsageError(option + ": expected a number, got '" + text + "'");
            }

            uint64_t value = 0;
            for (std::size_t index = first_digit; index < text.size(); ++index) {
                const int digit = digit_value(text[index], base);
                if (digit < 0) {
                    throw UsageError(option + ": expected a number, got '" + text + "'");
                }
                if (value > (std::numeric_limits<uint64_t>::max() - digit) / base) {
                    throw UsageError(option + ": number too large: '" + text + "'");
                }
                value = value * base + static_cast<uint64_t>(digit);
            }
            if (value == 0) {
                throw UsageError(option + ": must be greater than zero");
            }
            return value;
        }
    }

    CliOptions parse_cli(const std::vector<std::string>& arguments) {
        CliOptions options;
        bool predictor_given = false;
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            const std::string& argument = arguments[index];
            const auto next_value = [&]() -> const std::string& {
                if (index + 1 >= arguments.size()) {
                    throw UsageError(argument + ": missing value");
                }
                return arguments[++index];
            };

            if (argument == "--help") {
                options.show_help = true;
            } else if (argument == "--version") {
                options.show_version = true;
            } else if (argument == "--mode") {
                const std::string& mode = next_value();
                if (mode == "functional") {
                    options.mode = Mode::Functional;
                } else if (mode == "pipeline") {
                    options.mode = Mode::Pipeline;
                } else {
                    throw UsageError("--mode: unknown mode '" + mode + "'");
                }
            } else if (argument == "--no-forwarding") {
                options.forwarding = false;
            } else if (argument == "--predictor") {
                options.predictor = next_value();
                if (options.predictor != "bht" && options.predictor != "not-taken") {
                    throw UsageError("--predictor: unknown predictor '" + options.predictor + "'");
                }
                predictor_given = true;
            } else if (argument == "--max-instructions") {
                options.max_instructions = parse_positive_number(argument, next_value());
            } else if (argument == "--memory-size") {
                const uint64_t memory_size = parse_positive_number(argument, next_value());
                if (memory_size > MAX_MEMORY_SIZE) {
                    throw UsageError("--memory-size: must be at most 4 GiB");
                }
                options.memory_size = static_cast<std::size_t>(memory_size);
            } else if (!argument.empty() && argument[0] == '-') {
                throw UsageError("unknown option '" + argument + "'");
            } else if (options.program_path.empty()) {
                options.program_path = argument;
            } else {
                throw UsageError("unexpected argument '" + argument + "'");
            }
        }

        if (options.program_path.empty() && !options.show_help && !options.show_version) {
            throw UsageError("missing program file");
        }
        if (!options.forwarding && options.mode != Mode::Pipeline) {
            throw UsageError("--no-forwarding requires --mode pipeline");
        }
        if (predictor_given && options.mode != Mode::Pipeline) {
            throw UsageError("--predictor requires --mode pipeline");
        }
        return options;
    }

    int run_cli(const std::vector<std::string>& arguments, std::ostream& out, std::ostream& err) {
        CliOptions options;
        try {
            options = parse_cli(arguments);
        } catch (const UsageError& error) {
            err << "error: " << error.what() << "\n" << "try 'rv32i_simulator --help'\n";
            return EXIT_STATUS_USAGE_OR_LOAD_ERROR;
        }

        if (options.show_help) {
            out << USAGE;
            return 0;
        }
        if (options.show_version) {
            out << "rv32i_simulator " << version() << "\n";
            return 0;
        }

        mem::Memory memory(options.memory_size);
        io::LoadedProgram program;
        try {
            program = io::load_flat_binary(memory, options.program_path);
        } catch (const io::LoadError& error) {
            err << "error: " << error.what() << "\n";
            return EXIT_STATUS_USAGE_OR_LOAD_ERROR;
        }

        StopInfo stop;
        if (options.mode == Mode::Pipeline) {
            PipelineConfig config;
            config.forwarding = options.forwarding;
            PipelineSim sim(memory, program.entry_pc, config,
                            predict::make_predictor(options.predictor));
            stop = sim.run(options.max_instructions);
            const PipelineCounters& counters = sim.counters();
            err << describe(stop) << "; " << sim.instructions_retired()
                << " instructions retired; " << counters.cycles << " cycles, CPI "
                << format_cpi(counters.cycles, sim.instructions_retired()) << "; branches "
                << counters.branches << ", mispredicted " << counters.branch_mispredictions
                << " (accuracy "
                << format_accuracy(counters.branches, counters.branch_mispredictions)
                << "); jumps " << counters.jumps << ", mispredicted "
                << counters.jump_mispredictions << " (accuracy "
                << format_accuracy(counters.jumps, counters.jump_mispredictions) << ")\n";
        } else {
            FunctionalSim sim(memory, program.entry_pc);
            stop = sim.run(options.max_instructions);
            err << describe(stop) << "; " << sim.instructions_retired()
                << " instructions retired\n";
        }
        if (stop.reason == StopReason::Exit) {
            return static_cast<int>(stop.exit_code & 0xFFu);  // POSIX exit statuses are 8-bit
        }
        return EXIT_STATUS_ABNORMAL_STOP;
    }
}
