#include <gtest/gtest.h>
#include "rv/sim/cli.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace rv::sim;

namespace {
    std::optional<UsageError> capture_usage_error(const std::vector<std::string>& arguments) {
        try {
            parse_cli(arguments);
        } catch (const UsageError& error) {
            return error;
        }
        return std::nullopt;
    }

    bool contains(const std::string& text, const std::string& fragment) {
        return text.find(fragment) != std::string::npos;
    }
}

// --- Parsing ---------------------------------------------------------------------

TEST(CliTest, ProgramPathAloneUsesDefaults) {
    const CliOptions options = parse_cli({"program.bin"});
    EXPECT_EQ(options.program_path, "program.bin");
    EXPECT_EQ(options.mode, Mode::Functional);
    EXPECT_EQ(options.max_instructions, FunctionalSim::DEFAULT_INSTRUCTION_LIMIT);
    EXPECT_EQ(options.memory_size, rv::mem::Memory::DEFAULT_SIZE);
    EXPECT_FALSE(options.show_help);
    EXPECT_FALSE(options.show_version);
}

TEST(CliTest, ParsesDecimalAndHexNumbers) {
    const CliOptions options = parse_cli(
        {"--max-instructions", "500", "--memory-size", "0x10000", "--mode", "functional", "p.bin"});
    EXPECT_EQ(options.max_instructions, 500u);
    EXPECT_EQ(options.memory_size, 0x10000u);
    EXPECT_EQ(options.program_path, "p.bin");

    EXPECT_EQ(parse_cli({"--max-instructions", "0xFFFFFFFFFFFFFFFF", "p.bin"}).max_instructions,
              UINT64_MAX);
    EXPECT_EQ(parse_cli({"--memory-size", "0x100000000", "p.bin"}).memory_size,
              std::size_t{1} << 32);
}

TEST(CliTest, RejectsMalformedNumbers) {
    for (const char* value : {"-5", "+5", "12abc", "", "0", "0x", "0x1g", "0x0",
                              "18446744073709551616", "0x10000000000000000"}) {
        EXPECT_TRUE(capture_usage_error({"--max-instructions", value, "p.bin"}).has_value())
            << "'" << value << "'";
    }
}

TEST(CliTest, RejectsMemorySizeAboveFourGibibytes) {
    const auto error = capture_usage_error({"--memory-size", "0x100000001", "p.bin"});
    ASSERT_TRUE(error.has_value());
    EXPECT_TRUE(contains(error->what(), "--memory-size")) << error->what();
}

TEST(CliTest, RejectsUnknownOptionsAndMissingValues) {
    EXPECT_TRUE(capture_usage_error({"--bogus", "p.bin"}).has_value());
    EXPECT_TRUE(capture_usage_error({"p.bin", "--max-instructions"}).has_value());
    EXPECT_TRUE(capture_usage_error({"p.bin", "--mode"}).has_value());
}

TEST(CliTest, RequiresExactlyOneProgram) {
    EXPECT_TRUE(capture_usage_error({}).has_value());
    EXPECT_TRUE(capture_usage_error({"--max-instructions", "10"}).has_value());
    EXPECT_TRUE(capture_usage_error({"a.bin", "b.bin"}).has_value());
}

TEST(CliTest, OnlyFunctionalModeIsAvailable) {
    const auto pipeline = capture_usage_error({"--mode", "pipeline", "p.bin"});
    ASSERT_TRUE(pipeline.has_value());
    EXPECT_TRUE(contains(pipeline->what(), "not implemented")) << pipeline->what();
    EXPECT_TRUE(capture_usage_error({"--mode", "turbo", "p.bin"}).has_value());
}

TEST(CliTest, HelpAndVersionNeedNoProgram) {
    EXPECT_TRUE(parse_cli({"--help"}).show_help);
    EXPECT_TRUE(parse_cli({"--version"}).show_version);
}
