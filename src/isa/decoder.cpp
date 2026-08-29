#include "rv/isa/decoder.hpp"

namespace rv::isa {
    DecodedInstr Decoder::decode(uint32_t raw, uint32_t pc) {
        DecodedInstr decoded_instr;
        decoded_instr.raw = raw;
        decoded_instr.pc = pc;

        return decoded_instr;
    }

    int32_t Decoder::extract_imm_i(uint32_t raw) {
        return 0; // TODO: Implement
    }

    int32_t Decoder::extract_imm_s(uint32_t raw) {
        return 0; // TODO: Implement
    }

    int32_t Decoder::extract_imm_b(uint32_t raw) {
        return 0; // TODO: Implement
    }

    int32_t Decoder::extract_imm_u(uint32_t raw) {
        return 0; // TODO: Implement
    }

    int32_t Decoder::extract_imm_j(uint32_t raw) {
        return 0; // TODO: Implement
    }
}