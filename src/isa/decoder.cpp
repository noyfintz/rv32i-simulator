#include "rv/isa/instruction.hpp"
#include "rv/isa/decoder.hpp"

namespace rv::isa {

    namespace {
        // Sign extends the low "bit_width" bits of "value" to a full int32_t.
        constexpr int32_t sign_extend(uint32_t value, int bit_width) {
            const uint32_t mask = 1u << (bit_width - 1);
            return static_cast<int32_t>((value ^ mask) - mask);
        }

        // Extracts imm field (12 bits) from I-Type instruction,
        // imm[11:0] <- instr[31:20], sign-extended.
        int32_t extract_imm_i(const uint32_t raw) {
            return static_cast<int32_t>(raw) >> 20;
        }

        // Extracts imm field (12 bits) from S-Type instruction
        // imm[11:5|4:0] <- instr[31:25|11:7], sign-extended.
        int32_t extract_imm_s(const uint32_t raw) {
            const uint32_t imm_4_0 = (raw >> 7) & 0x1F;
            const uint32_t imm_11_5 = (raw >> 25) & 0x7F;
            const uint32_t imm = (imm_11_5 << 5) | imm_4_0;
            return sign_extend(imm, 12);
        }

        // Extracts imm field (13 bits) from B-Type instruction
        // imm[12|11|10:5|4:1] <- instr[31|7|30:25|11:8], sign-extended.
        // imm[0] is always 0.
        int32_t extract_imm_b(const uint32_t raw) {
            const uint32_t imm_4_1 = (raw >> 8) & 0xF;
            const uint32_t imm_10_5 = (raw >> 25) & 0x3F;
            const uint32_t imm_11 = (raw >> 7) & 0x1;
            const uint32_t imm_12 = (raw >> 31) & 0x1;
            const uint32_t imm = (imm_12 << 12) | (imm_11 << 11) |
                                (imm_10_5 << 5) | (imm_4_1 << 1);
            return sign_extend(imm, 13);
        }

        // Extracts imm field (20 bits) from U-Type instruction,
        // imm[31:12] <- instr[31:12].
        int32_t extract_imm_u(const uint32_t raw) {
            return static_cast<int32_t>(raw & 0xFFFFF000);
        }

        // Extracts imm field (21 bits) from U-Type instruction
        // imm[20|19:12|11|10:1] <- instr[31|19:12|20|30:21], sign-extended.
        // imm[0] is always 0.
        int32_t extract_imm_j(const uint32_t raw) {
            const uint32_t imm_10_1 = (raw >> 21) & 0x3FF;
            const uint32_t imm_11 = (raw >> 20) & 0x1;
            const uint32_t imm_19_12 = (raw >> 12) & 0xFF;
            const uint32_t imm_20 = (raw >> 31) & 0x1;
            const uint32_t imm = (imm_20 << 20) | (imm_19_12 << 12)
                                | (imm_11 << 11) | (imm_10_1 << 1);
            return sign_extend(imm, 21);
        }
    }

    DecodedInstr Decoder::decode(const uint32_t raw, const uint32_t pc) {
        DecodedInstr decoded_instr;
        decoded_instr.raw = raw;
        decoded_instr.pc = pc;

        return decoded_instr;
    }

}