#include <gtest/gtest.h>
#include "rv/sim/memory_access.hpp"

#include <stdexcept>

using namespace rv::sim;
using rv::arch::AccessWidth;
using rv::arch::MemoryOp;
using rv::mem::Memory;

namespace {
    MemoryOp access(const AccessWidth width, const uint32_t address, const uint32_t value = 0) {
        MemoryOp op;
        op.width = width;
        op.address = address;
        op.store_value = value;
        return op;
    }
}

TEST(MemoryAccessTest, LoadsReturnRawUnextendedValues) {
    Memory memory(64);
    memory.store32(8, 0x8899AABBu);
    EXPECT_EQ(perform_load(memory, access(AccessWidth::Byte, 8)), 0xBBu);
    EXPECT_EQ(perform_load(memory, access(AccessWidth::Half, 8)), 0xAABBu);
    EXPECT_EQ(perform_load(memory, access(AccessWidth::Word, 8)), 0x8899AABBu);
}

TEST(MemoryAccessTest, StoresWriteOnlyTheAccessWidth) {
    Memory memory(64);
    perform_store(memory, access(AccessWidth::Byte, 0, 0x12345678u));
    perform_store(memory, access(AccessWidth::Half, 4, 0x12345678u));
    perform_store(memory, access(AccessWidth::Word, 8, 0x12345678u));
    EXPECT_EQ(memory.load32(0), 0x00000078u);
    EXPECT_EQ(memory.load32(4), 0x00005678u);
    EXPECT_EQ(memory.load32(8), 0x12345678u);
}

TEST(MemoryAccessTest, GuestFaultsPropagateAsMemoryFault) {
    Memory memory(64);
    EXPECT_THROW(perform_load(memory, access(AccessWidth::Word, 2)), rv::mem::MemoryFault);
    EXPECT_THROW(perform_store(memory, access(AccessWidth::Word, 64)), rv::mem::MemoryFault);
}

TEST(MemoryAccessTest, InvalidWidthIsAnInternalError) {
    Memory memory(64);
    const auto invalid_width = static_cast<AccessWidth>(3);
    EXPECT_THROW(perform_load(memory, access(invalid_width, 0)), std::logic_error);
    EXPECT_THROW(perform_store(memory, access(invalid_width, 0)), std::logic_error);
    EXPECT_EQ(memory.load32(0), 0u);
}
