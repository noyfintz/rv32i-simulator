#include <gtest/gtest.h>
#include "rv/arch/execute.hpp"

#include <stdexcept>

using namespace rv::arch;

namespace {
    constexpr bool SIGNED = true;
    constexpr bool UNSIGNED = false;
}

TEST(ExtendLoadTest, SignExtendsBytes) {
    EXPECT_EQ(extend_load(0x7F, AccessWidth::Byte, SIGNED), 0x0000007Fu);
    EXPECT_EQ(extend_load(0x80, AccessWidth::Byte, SIGNED), 0xFFFFFF80u);
    EXPECT_EQ(extend_load(0xFF, AccessWidth::Byte, SIGNED), 0xFFFFFFFFu);
}

TEST(ExtendLoadTest, ZeroExtendsBytes) {
    EXPECT_EQ(extend_load(0x80, AccessWidth::Byte, UNSIGNED), 0x00000080u);
    EXPECT_EQ(extend_load(0xFF, AccessWidth::Byte, UNSIGNED), 0x000000FFu);
}

TEST(ExtendLoadTest, SignExtendsHalfwords) {
    EXPECT_EQ(extend_load(0x7FFF, AccessWidth::Half, SIGNED), 0x00007FFFu);
    EXPECT_EQ(extend_load(0x8000, AccessWidth::Half, SIGNED), 0xFFFF8000u);
    EXPECT_EQ(extend_load(0xFFFF, AccessWidth::Half, SIGNED), 0xFFFFFFFFu);
}

TEST(ExtendLoadTest, ZeroExtendsHalfwords) {
    EXPECT_EQ(extend_load(0x8000, AccessWidth::Half, UNSIGNED), 0x00008000u);
    EXPECT_EQ(extend_load(0xFFFF, AccessWidth::Half, UNSIGNED), 0x0000FFFFu);
}

TEST(ExtendLoadTest, WordsPassThroughUnchanged) {
    EXPECT_EQ(extend_load(0x80000000u, AccessWidth::Word, SIGNED), 0x80000000u);
    EXPECT_EQ(extend_load(0x80000000u, AccessWidth::Word, UNSIGNED), 0x80000000u);
    EXPECT_EQ(extend_load(0x12345678u, AccessWidth::Word, SIGNED), 0x12345678u);
}

TEST(ExtendLoadTest, IgnoresBitsAboveTheAccessWidth) {
    EXPECT_EQ(extend_load(0xABCD12F0u, AccessWidth::Byte, SIGNED), 0xFFFFFFF0u);
    EXPECT_EQ(extend_load(0xABCD12F0u, AccessWidth::Byte, UNSIGNED), 0x000000F0u);
    EXPECT_EQ(extend_load(0xABCD12F0u, AccessWidth::Half, SIGNED), 0x000012F0u);
    EXPECT_EQ(extend_load(0xABCD92F0u, AccessWidth::Half, UNSIGNED), 0x000092F0u);
}

TEST(ExtendLoadTest, ZeroStaysZero) {
    for (const AccessWidth width : {AccessWidth::Byte, AccessWidth::Half, AccessWidth::Word}) {
        EXPECT_EQ(extend_load(0, width, SIGNED), 0u);
        EXPECT_EQ(extend_load(0, width, UNSIGNED), 0u);
    }
}

// An out-of-range width is a simulator bug: it must fail even under NDEBUG.
TEST(ExtendLoadTest, RejectsInvalidWidth) {
    const auto invalid_width = static_cast<AccessWidth>(3);
    EXPECT_THROW(extend_load(0x12345678u, invalid_width, SIGNED), std::logic_error);
    EXPECT_THROW(extend_load(0x12345678u, invalid_width, UNSIGNED), std::logic_error);
}
