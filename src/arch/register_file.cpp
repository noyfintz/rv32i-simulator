#include "rv/arch/register_file.hpp"

#include <cassert>

namespace rv::arch {
    namespace {
        constexpr const char* ABI_NAMES[NUM_REGISTERS] = {
            "zero", "ra", "sp", "gp", "tp", "t0", "t1", "t2",
            "s0",   "s1", "a0", "a1", "a2", "a3", "a4", "a5",
            "a6",   "a7", "s2", "s3", "s4", "s5", "s6", "s7",
            "s8",   "s9", "s10", "s11", "t3", "t4", "t5", "t6",
        };
    }

    // An out-of-range index can only come from a simulator bug: the decoder
    // extracts 5-bit register fields, so guest programs cannot produce one.
    uint32_t RegisterFile::read(const uint32_t index) const {
        assert(index < NUM_REGISTERS);
        return registers_[index];
    }

    // The single place x0 is enforced: since registers_[0] can never be
    // written, read() and values() need no special case.
    void RegisterFile::write(const uint32_t index, const uint32_t value) {
        assert(index < NUM_REGISTERS);
        if (index != 0) {
            registers_[index] = value;
        }
    }

    const RegisterFile::Values& RegisterFile::values() const { return registers_; }

    void RegisterFile::reset() { registers_.fill(0); }

    const char* abi_name(const uint32_t index) {
        return index < NUM_REGISTERS ? ABI_NAMES[index] : "?";
    }
}
