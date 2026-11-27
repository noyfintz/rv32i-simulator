#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace rv::mem {
    enum class AccessType : uint8_t { Load, Store };
    enum class FaultReason : uint8_t { OutOfBounds, Misaligned };

    /**
     * A guest program accessed memory it may not access. This is a runtime
     * error of the guest, not a simulator bug, so it is an exception.
     */
    class MemoryFault : public std::runtime_error {
    public:
        MemoryFault(uint32_t address, std::size_t size, AccessType access, FaultReason reason);

        uint32_t address() const { return address_; }
        std::size_t size() const { return size_; }
        AccessType access() const { return access_; }
        FaultReason reason() const { return reason_; }

    private:
        uint32_t address_;
        std::size_t size_;
        AccessType access_;
        FaultReason reason_;
    };

    /**
     * Flat, byte-addressable, little-endian memory starting at address 0.
     *
     * Accesses must be naturally aligned and are validated before anything is
     * written, so a faulting store leaves memory unchanged. Loads return raw
     * unsigned values: sign extension (LB/LH) is instruction semantics, applied
     * by the load-extension helper wherever the load is committed.
     */
    class Memory {
    public:
        static constexpr std::size_t DEFAULT_SIZE = std::size_t{1} << 20; // 1 MiB

        // Throws std::invalid_argument if size_bytes is 0 or exceeds the
        // 4 GiB address space.
        explicit Memory(std::size_t size_bytes = DEFAULT_SIZE);

        uint8_t load8(uint32_t address) const;
        uint16_t load16(uint32_t address) const;
        uint32_t load32(uint32_t address) const;

        void store8(uint32_t address, uint8_t value);
        void store16(uint32_t address, uint16_t value);
        void store32(uint32_t address, uint32_t value);

        // Copies a program image or data block; no alignment requirement.
        void write_block(uint32_t address, const uint8_t* data, std::size_t count);

        std::size_t size() const;

        // Snapshot of all bytes, for differential tests.
        const std::vector<uint8_t>& bytes() const;

    private:
        std::vector<uint8_t> bytes_;
    };
}
