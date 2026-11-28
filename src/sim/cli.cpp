#include "rv/sim/cli.hpp"

#include <limits>

namespace rv::sim {
    namespace {
        constexpr uint64_t MAX_MEMORY_SIZE = uint64_t{1} << 32;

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
                if (mode == "pipeline") {
                    throw UsageError("--mode pipeline: not implemented yet");
                }
                if (mode != "functional") {
                    throw UsageError("--mode: unknown mode '" + mode + "'");
                }
                options.mode = Mode::Functional;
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
        return options;
    }
}
