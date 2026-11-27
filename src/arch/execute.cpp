#include "rv/arch/execute.hpp"

namespace rv::arch {
    namespace {
        // Sign-extends the low bit_count bits of value using only unsigned
        // arithmetic, so no implementation-defined signed conversion is needed.
        constexpr uint32_t sign_extend_from(const uint32_t value, const uint32_t bit_count) {
            const uint32_t sign_bit = 1u << (bit_count - 1);
            return (value ^ sign_bit) - sign_bit;
        }
    }

    uint32_t extend_load(const uint32_t raw_value, const AccessWidth width, const bool sign_extend) {
        if (width == AccessWidth::Word) {
            return raw_value;
        }
        const uint32_t bit_count = 8u * static_cast<uint32_t>(width);
        const uint32_t value = raw_value & ((1u << bit_count) - 1);
        return sign_extend ? sign_extend_from(value, bit_count) : value;
    }
}
