#pragma once
#include "rv/isa/instruction.hpp"

namespace rv::isa {
    /**
     * Decoder class responsible for decode stage.
     */
    class Decoder {
    public:
        /** Decodes a raw 32-bit instruction.
         *
         * @param raw The raw 32-bit instruction word from memory.
         * @param pc The current program counter value (defaults to 0).
         * @return A DecodedInstr object containing the extracted fields.
         */
        static DecodedInstr decode(uint32_t raw, uint32_t pc = 0);

    };
}