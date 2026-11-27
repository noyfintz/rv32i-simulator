#include <gtest/gtest.h>
#include "rv/mem/memory.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace rv::mem;

namespace {
    constexpr std::size_t SMALL_SIZE = 64;

    // Runs an access and returns the fault it raised, so tests can check the
    // fault details rather than only that something was thrown.
    template <typename Access>
    std::optional<MemoryFault> capture_fault(Access&& access) {
        try {
            access();
        } catch (const MemoryFault& fault) {
            return fault;
        }
        return std::nullopt;
    }

    void expect_fault(const std::optional<MemoryFault>& fault, const uint32_t address,
                      const std::size_t size, const AccessType access,
                      const FaultReason reason) {
        ASSERT_TRUE(fault.has_value()) << "no MemoryFault was thrown";
        EXPECT_EQ(fault->address(), address);
        EXPECT_EQ(fault->size(), size);
        EXPECT_EQ(fault->access(), access);
        EXPECT_EQ(fault->reason(), reason);
    }
}

// --- Construction ------------------------------------------------------------

TEST(MemoryTest, DefaultsToOneMebibyteOfZeroes) {
    const Memory memory;
    EXPECT_EQ(memory.size(), std::size_t{1} << 20);
    ASSERT_EQ(memory.bytes().size(), memory.size());
    EXPECT_TRUE(std::all_of(memory.bytes().begin(), memory.bytes().end(),
                            [](const uint8_t byte) { return byte == 0; }));
}

TEST(MemoryTest, RejectsInvalidSizes) {
    EXPECT_THROW(Memory(0), std::invalid_argument);
    if constexpr (sizeof(std::size_t) > sizeof(uint32_t)) {
        constexpr std::size_t FOUR_GIB = std::size_t{1} << 32;
        EXPECT_THROW(Memory(FOUR_GIB + 1), std::invalid_argument);
    }
}

// --- Byte order and widths ---------------------------------------------------

TEST(MemoryTest, ByteRoundTripIsNotSignExtended) {
    Memory memory(SMALL_SIZE);
    memory.store8(3, 0xFF);
    EXPECT_EQ(memory.load8(3), 0xFFu);
    EXPECT_EQ(memory.load32(0), 0xFF000000u);
}

TEST(MemoryTest, StoresWordsLittleEndian) {
    Memory memory(SMALL_SIZE);
    memory.store32(8, 0x11223344u);
    const std::vector<uint8_t>& bytes = memory.bytes();
    ASSERT_EQ(bytes.size(), SMALL_SIZE);
    EXPECT_EQ(bytes[8], 0x44u);
    EXPECT_EQ(bytes[9], 0x33u);
    EXPECT_EQ(bytes[10], 0x22u);
    EXPECT_EQ(bytes[11], 0x11u);
}

TEST(MemoryTest, NarrowLoadsReadLittleEndianSubwords) {
    Memory memory(SMALL_SIZE);
    memory.store32(8, 0x11223344u);
    EXPECT_EQ(memory.load32(8), 0x11223344u);
    EXPECT_EQ(memory.load16(8), 0x3344u);
    EXPECT_EQ(memory.load16(10), 0x1122u);
    EXPECT_EQ(memory.load8(8), 0x44u);
    EXPECT_EQ(memory.load8(11), 0x11u);
}

TEST(MemoryTest, HalfwordRoundTripWithHighBitSet) {
    Memory memory(SMALL_SIZE);
    memory.store16(6, 0x8001);
    EXPECT_EQ(memory.load16(6), 0x8001u);
    EXPECT_EQ(memory.load8(6), 0x01u);
    EXPECT_EQ(memory.load8(7), 0x80u);
}

// --- Bounds and alignment ----------------------------------------------------

TEST(MemoryTest, AccessesUpToTheLastByteSucceedAndOnePastFaults) {
    Memory memory(SMALL_SIZE);
    const auto end = static_cast<uint32_t>(SMALL_SIZE);

    memory.store8(end - 1, 0xAB);
    EXPECT_EQ(memory.load8(end - 1), 0xABu);
    memory.store16(end - 2, 0xBEEF);
    EXPECT_EQ(memory.load16(end - 2), 0xBEEFu);
    memory.store32(end - 4, 0xCAFEF00Du);
    EXPECT_EQ(memory.load32(end - 4), 0xCAFEF00Du);

    expect_fault(capture_fault([&] { memory.load8(end); }), end, 1, AccessType::Load,
                 FaultReason::OutOfBounds);
    expect_fault(capture_fault([&] { memory.load16(end); }), end, 2, AccessType::Load,
                 FaultReason::OutOfBounds);
    expect_fault(capture_fault([&] { memory.load32(end); }), end, 4, AccessType::Load,
                 FaultReason::OutOfBounds);
    expect_fault(capture_fault([&] { memory.store32(end, 0); }), end, 4, AccessType::Store,
                 FaultReason::OutOfBounds);
}

TEST(MemoryTest, MisalignedAccessesFault) {
    Memory memory(SMALL_SIZE);
    expect_fault(capture_fault([&] { memory.load16(1); }), 1, 2, AccessType::Load,
                 FaultReason::Misaligned);
    expect_fault(capture_fault([&] { memory.load32(2); }), 2, 4, AccessType::Load,
                 FaultReason::Misaligned);
    expect_fault(capture_fault([&] { memory.store32(1, 0); }), 1, 4, AccessType::Store,
                 FaultReason::Misaligned);
}

TEST(MemoryTest, MisalignmentIsReportedBeforeOutOfBounds) {
    const Memory memory(SMALL_SIZE);
    expect_fault(capture_fault([&] { memory.load32(0xFFFFFFFEu); }), 0xFFFFFFFEu, 4,
                 AccessType::Load, FaultReason::Misaligned);
}

TEST(MemoryTest, AddressAtTopOfAddressSpaceDoesNotWrapAround) {
    const Memory memory(SMALL_SIZE);
    expect_fault(capture_fault([&] { memory.load32(0xFFFFFFFCu); }), 0xFFFFFFFCu, 4,
                 AccessType::Load, FaultReason::OutOfBounds);
}

TEST(MemoryTest, AccessWiderThanMemoryFaults) {
    const Memory memory(2);
    expect_fault(capture_fault([&] { memory.load32(0); }), 0, 4, AccessType::Load,
                 FaultReason::OutOfBounds);
}

TEST(MemoryTest, FaultingStoresLeaveMemoryUnchanged) {
    // 6 bytes: a word store at 4 is aligned but straddles the end, so a
    // byte-by-byte store without an upfront check would write bytes 4 and 5.
    Memory memory(6);
    const std::vector<uint8_t> before = memory.bytes();

    EXPECT_TRUE(capture_fault([&] { memory.store32(4, 0xFFFFFFFFu); }).has_value());
    EXPECT_TRUE(capture_fault([&] { memory.store32(1, 0xFFFFFFFFu); }).has_value());
    EXPECT_EQ(memory.bytes(), before);
}

TEST(MemoryTest, FaultMessageDescribesTheAccess) {
    Memory memory(SMALL_SIZE);
    const auto misaligned_load = capture_fault([&] { memory.load32(2); });
    ASSERT_TRUE(misaligned_load.has_value());
    EXPECT_EQ(std::string(misaligned_load->what()),
              "load of 4 byte(s) at 0x00000002: misaligned");

    const auto out_of_bounds_store = capture_fault([&] { memory.store8(0x40, 0); });
    ASSERT_TRUE(out_of_bounds_store.has_value());
    EXPECT_EQ(std::string(out_of_bounds_store->what()),
              "store of 1 byte(s) at 0x00000040: out of bounds");
}

// --- write_block --------------------------------------------------------------

TEST(MemoryTest, WriteBlockNeedsNoAlignment) {
    Memory memory(SMALL_SIZE);
    const uint8_t data[] = {0xDE, 0xAD, 0xBE, 0xEF, 0x01};
    memory.write_block(3, data, sizeof(data));
    ASSERT_EQ(memory.bytes().size(), SMALL_SIZE);
    for (std::size_t offset = 0; offset < sizeof(data); ++offset) {
        EXPECT_EQ(memory.bytes()[3 + offset], data[offset]) << "offset " << offset;
    }
    EXPECT_EQ(memory.bytes()[2], 0u);
    EXPECT_EQ(memory.bytes()[8], 0u);
}

TEST(MemoryTest, WriteBlockPastTheEndFaultsAndWritesNothing) {
    Memory memory(8);
    const std::vector<uint8_t> before = memory.bytes();
    const uint8_t data[] = {1, 2, 3, 4};
    expect_fault(capture_fault([&] { memory.write_block(6, data, sizeof(data)); }), 6,
                 sizeof(data), AccessType::Store, FaultReason::OutOfBounds);
    EXPECT_EQ(memory.bytes(), before);
}

TEST(MemoryTest, EmptyWriteBlockIsANoOp) {
    Memory memory(SMALL_SIZE);
    const std::vector<uint8_t> before = memory.bytes();
    EXPECT_FALSE(capture_fault([&] { memory.write_block(0, nullptr, 0); }).has_value());
    EXPECT_EQ(memory.bytes(), before);
}

TEST(MemoryTest, WriteBlockEndingAtTheLastByteSucceeds) {
    Memory memory(8);
    const uint8_t data[] = {0x11, 0x22, 0x33};
    memory.write_block(5, data, sizeof(data));
    ASSERT_EQ(memory.bytes().size(), 8u);
    EXPECT_EQ(memory.bytes()[5], 0x11u);
    EXPECT_EQ(memory.bytes()[6], 0x22u);
    EXPECT_EQ(memory.bytes()[7], 0x33u);
}
