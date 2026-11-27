#include "rv/mem/memory.hpp"

#include <cstdio>
#include <string>

namespace rv::mem {
    namespace {
        constexpr uint64_t ADDRESS_SPACE_SIZE = uint64_t{1} << 32;

        std::string describe_fault(const uint32_t address, const std::size_t size,
                                   const AccessType access, const FaultReason reason) {
            const char* access_name = (access == AccessType::Load) ? "load" : "store";
            const char* reason_name =
                (reason == FaultReason::Misaligned) ? "misaligned" : "out of bounds";
            char message[96];
            std::snprintf(message, sizeof(message), "%s of %zu byte(s) at 0x%08x: %s",
                          access_name, size, static_cast<unsigned>(address), reason_name);
            return message;
        }

        // Written as "address > memory_size - size" rather than
        // "address + size > memory_size" so the sum cannot overflow; the
        // "size > memory_size" guard keeps the subtraction from underflowing.
        void check_bounds(const std::size_t memory_size, const uint32_t address,
                          const std::size_t size, const AccessType access) {
            if (size > memory_size || address > memory_size - size) {
                throw MemoryFault(address, size, access, FaultReason::OutOfBounds);
            }
        }

        // Alignment is checked first: the RISC-V privileged spec gives
        // address-misaligned exceptions priority over access faults.
        void check_access(const std::size_t memory_size, const uint32_t address,
                          const std::size_t width, const AccessType access) {
            if (address % width != 0) {
                throw MemoryFault(address, width, access, FaultReason::Misaligned);
            }
            check_bounds(memory_size, address, width, access);
        }
    }

    MemoryFault::MemoryFault(const uint32_t address, const std::size_t size,
                             const AccessType access, const FaultReason reason)
        : std::runtime_error(describe_fault(address, size, access, reason)),
          address_(address), size_(size), access_(access), reason_(reason) {}

    // Validated before allocating, so an oversized request never reaches the
    // allocator.
    Memory::Memory(const std::size_t size_bytes) {
        if (size_bytes == 0 || size_bytes > ADDRESS_SPACE_SIZE) {
            throw std::invalid_argument("memory size must be between 1 byte and 4 GiB");
        }
        bytes_.assign(size_bytes, 0);
    }

    // Multi-byte values are assembled byte by byte in uint32_t, so the result
    // is little-endian whatever the host byte order, and no promoted int is
    // ever shifted into its sign bit.
    uint8_t Memory::load8(const uint32_t address) const {
        check_access(bytes_.size(), address, 1, AccessType::Load);
        return bytes_[address];
    }

    uint16_t Memory::load16(const uint32_t address) const {
        check_access(bytes_.size(), address, 2, AccessType::Load);
        const uint32_t low = bytes_[address];
        const uint32_t high = bytes_[address + 1];
        return static_cast<uint16_t>(low | (high << 8));
    }

    uint32_t Memory::load32(const uint32_t address) const {
        check_access(bytes_.size(), address, 4, AccessType::Load);
        uint32_t value = 0;
        for (uint32_t offset = 0; offset < 4; ++offset) {
            value |= static_cast<uint32_t>(bytes_[address + offset]) << (8 * offset);
        }
        return value;
    }

    void Memory::store8(const uint32_t address, const uint8_t value) {
        check_access(bytes_.size(), address, 1, AccessType::Store);
        bytes_[address] = value;
    }

    void Memory::store16(const uint32_t address, const uint16_t value) {
        check_access(bytes_.size(), address, 2, AccessType::Store);
        bytes_[address] = static_cast<uint8_t>(value);
        bytes_[address + 1] = static_cast<uint8_t>(value >> 8);
    }

    void Memory::store32(const uint32_t address, const uint32_t value) {
        check_access(bytes_.size(), address, 4, AccessType::Store);
        for (uint32_t offset = 0; offset < 4; ++offset) {
            bytes_[address + offset] = static_cast<uint8_t>(value >> (8 * offset));
        }
    }

    void Memory::write_block(const uint32_t address, const uint8_t* data, const std::size_t count) {
        check_bounds(bytes_.size(), address, count, AccessType::Store);
        for (std::size_t offset = 0; offset < count; ++offset) {
            bytes_[address + offset] = data[offset];
        }
    }

    std::size_t Memory::size() const { return bytes_.size(); }

    const std::vector<uint8_t>& Memory::bytes() const { return bytes_; }
}
