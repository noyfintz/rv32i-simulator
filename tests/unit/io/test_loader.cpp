#include <gtest/gtest.h>
#include "rv/io/loader.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../support/temp_file.hpp"

using namespace rv::io;
using rv::mem::Memory;
using rv::test::TempFile;

namespace {
    template <typename Load>
    std::optional<LoadError> capture_load_error(Load&& load) {
        try {
            load();
        } catch (const LoadError& error) {
            return error;
        }
        return std::nullopt;
    }

    bool contains(const std::string& text, const std::string& fragment) {
        return text.find(fragment) != std::string::npos;
    }
}

TEST(LoaderTest, LoadsImageAtLoadAddressAndReportsEntryPc) {
    Memory memory(64);
    const std::vector<uint8_t> image = {0x11, 0x22, 0x33, 0x44, 0x55};

    const LoadedProgram program = load_flat_image(memory, image, 8);
    EXPECT_EQ(program.load_address, 8u);
    EXPECT_EQ(program.size_bytes, 5u);
    EXPECT_EQ(program.entry_pc, 8u);
    for (std::size_t offset = 0; offset < image.size(); ++offset) {
        EXPECT_EQ(memory.bytes()[8 + offset], image[offset]) << "offset " << offset;
    }
    EXPECT_EQ(memory.bytes()[7], 0u);
    EXPECT_EQ(memory.bytes()[13], 0u);
}

TEST(LoaderTest, ImageEndingAtTheLastByteLoads) {
    Memory memory(16);
    const LoadedProgram program = load_flat_image(memory, std::vector<uint8_t>(8, 0xAB), 8);
    EXPECT_EQ(program.size_bytes, 8u);
    EXPECT_EQ(memory.bytes()[15], 0xABu);
}

TEST(LoaderTest, OversizedImageIsRejectedAndMemoryUnchanged) {
    Memory memory(16);
    const std::vector<uint8_t> before = memory.bytes();
    EXPECT_TRUE(capture_load_error([&] {
                    load_flat_image(memory, std::vector<uint8_t>(9, 0xAB), 8);
                }).has_value());
    EXPECT_EQ(memory.bytes(), before);
}

TEST(LoaderTest, LoadAddressPastTheEndIsRejected) {
    Memory memory(16);
    EXPECT_TRUE(capture_load_error([&] {
                    load_flat_image(memory, {0x01}, 16);
                }).has_value());
    EXPECT_TRUE(capture_load_error([&] {
                    load_flat_image(memory, {0x01, 0x02, 0x03, 0x04}, 0xFFFFFFFCu);
                }).has_value());
}

TEST(LoaderTest, MisalignedLoadAddressIsRejected) {
    Memory memory(64);
    const auto error = capture_load_error([&] { load_flat_image(memory, {0x13}, 2); });
    ASSERT_TRUE(error.has_value());
    EXPECT_TRUE(contains(error->what(), "aligned")) << error->what();
}

TEST(LoaderTest, EmptyImageIsRejected) {
    Memory memory(64);
    EXPECT_TRUE(capture_load_error([&] { load_flat_image(memory, {}); }).has_value());
}

TEST(LoaderTest, ElfImageIsRejectedAndMemoryUnchanged) {
    Memory memory(64);
    const std::vector<uint8_t> before = memory.bytes();
    const std::vector<uint8_t> elf_header = {0x7F, 'E', 'L', 'F', 1, 1, 1, 0};

    const auto error = capture_load_error([&] { load_flat_image(memory, elf_header); });
    ASSERT_TRUE(error.has_value());
    EXPECT_TRUE(contains(error->what(), "ELF")) << error->what();
    EXPECT_EQ(memory.bytes(), before);
}

TEST(LoaderTest, LoadsBinaryFileByteForByte) {
    const std::vector<uint8_t> image = {0x93, 0x00, 0x50, 0x00, 0x73, 0x00};
    const TempFile file;
    file.write(image);
    Memory memory(64);

    const LoadedProgram program = load_flat_binary(memory, file.path());
    EXPECT_EQ(program.entry_pc, 0u);
    EXPECT_EQ(program.size_bytes, image.size());
    EXPECT_EQ(std::vector<uint8_t>(memory.bytes().begin(), memory.bytes().begin() + 6), image);
}

TEST(LoaderTest, MissingFileIsRejectedWithItsPath) {
    Memory memory(64);
    const TempFile missing;  // never written, so the file does not exist
    const auto error = capture_load_error([&] { load_flat_binary(memory, missing.path()); });
    ASSERT_TRUE(error.has_value());
    EXPECT_TRUE(contains(error->what(), missing.path())) << error->what();
}

TEST(LoaderTest, FileLargerThanMemoryIsRejected) {
    const TempFile file;
    file.write(std::vector<uint8_t>(65, 1));
    Memory memory(64);
    const std::vector<uint8_t> before = memory.bytes();

    const auto error = capture_load_error([&] { load_flat_binary(memory, file.path()); });
    ASSERT_TRUE(error.has_value());
    EXPECT_TRUE(contains(error->what(), file.path())) << error->what();
    EXPECT_EQ(memory.bytes(), before);
}
