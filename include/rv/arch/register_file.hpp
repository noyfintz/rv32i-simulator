#pragma once
#include <array>
#include <cstdint>

namespace rv::arch {
    constexpr uint32_t NUM_REGISTERS = 32;

    /**
     * The 32 RV32I integer registers. x0 is hardwired to zero: writes to it are
     * dropped here, so every other component can treat x0 like any register.
     */
    class RegisterFile {
    public:
        using Values = std::array<uint32_t, NUM_REGISTERS>;

        uint32_t read(uint32_t index) const;
        void write(uint32_t index, uint32_t value);

        // Snapshot of all registers, for traces and differential tests.
        const Values& values() const;

        void reset();

    private:
        Values registers_{};
    };

    // ABI mnemonic of a register ("zero", "ra", "sp", ...), or "?" if out of range.
    const char* abi_name(uint32_t index);
}
