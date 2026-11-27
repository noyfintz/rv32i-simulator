#include <gtest/gtest.h>
#include "rv/arch/register_file.hpp"

#include <string>

using namespace rv::arch;

namespace {
    // Distinct, non-zero value per register, with the high bit set on odd
    // indices so sign-related bugs cannot hide behind small positive values.
    constexpr uint32_t pattern_for(const uint32_t index) {
        return (index % 2 == 0) ? 0x01010101u * index : 0x80000000u | index;
    }
}

TEST(RegisterFileTest, StartsWithAllRegistersZero) {
    const RegisterFile registers;
    for (uint32_t index = 0; index < NUM_REGISTERS; ++index) {
        EXPECT_EQ(registers.read(index), 0u) << "x" << index;
    }
}

TEST(RegisterFileTest, ReadReturnsLastWrittenValue) {
    RegisterFile registers;
    registers.write(5, 0xFFFFFFFFu);
    EXPECT_EQ(registers.read(5), 0xFFFFFFFFu);

    registers.write(5, 0x80000000u);
    EXPECT_EQ(registers.read(5), 0x80000000u);

    registers.write(31, 42u);
    EXPECT_EQ(registers.read(31), 42u);
}

TEST(RegisterFileTest, WritesToX0AreIgnored) {
    RegisterFile registers;
    registers.write(0, 0xDEADBEEFu);
    EXPECT_EQ(registers.read(0), 0u);
    EXPECT_EQ(registers.values()[0], 0u);
}

TEST(RegisterFileTest, RegistersAreIndependent) {
    RegisterFile registers;
    for (uint32_t index = 1; index < NUM_REGISTERS; ++index) {
        registers.write(index, pattern_for(index));
    }
    for (uint32_t index = 1; index < NUM_REGISTERS; ++index) {
        EXPECT_EQ(registers.read(index), pattern_for(index)) << "x" << index;
    }
}

TEST(RegisterFileTest, ValuesReflectsWrites) {
    RegisterFile registers;
    RegisterFile::Values expected{};
    for (uint32_t index = 1; index < NUM_REGISTERS; ++index) {
        registers.write(index, pattern_for(index));
        expected[index] = pattern_for(index);
    }
    EXPECT_EQ(registers.values(), expected);
}

TEST(RegisterFileTest, ResetClearsAllRegisters) {
    RegisterFile registers;
    for (uint32_t index = 1; index < NUM_REGISTERS; ++index) {
        registers.write(index, pattern_for(index));
    }
    registers.reset();
    EXPECT_EQ(registers.values(), RegisterFile::Values{});
}

TEST(RegisterFileTest, AbiNamesFollowTheStandardCallingConvention) {
    const char* const expected[NUM_REGISTERS] = {
        "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
        "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
        "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
        "s8",   "s9", "s10", "s11", "t3", "t4", "t5", "t6",
    };
    for (uint32_t index = 0; index < NUM_REGISTERS; ++index) {
        EXPECT_EQ(std::string(abi_name(index)), expected[index]) << "x" << index;
    }
    EXPECT_EQ(std::string(abi_name(NUM_REGISTERS)), "?");
}
