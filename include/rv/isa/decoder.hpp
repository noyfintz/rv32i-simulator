#pragma once
#include <rv/isa/instruction.hpp>

namespace rv::isa {
    class Decoder {
    public:
        static DecodedInstr decode(uint32_t raw, uint32_t pc = 0);

    private:
        static int32_t extract_imm_i(uint32_t raw);
        static int32_t extract_imm_s(uint32_t raw);
        static int32_t extract_imm_b(uint32_t raw);
        static int32_t extract_imm_u(uint32_t raw);
        static int32_t extract_imm_j(uint32_t raw);
    };
}