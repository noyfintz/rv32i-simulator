#pragma once
#include <cstdint>

#include "rv/isa/instruction.hpp"

namespace rv::arch {
    enum class AccessWidth : uint8_t { Byte = 1, Half = 2, Word = 4 };
    enum class MemoryOpKind : uint8_t { None, Load, Store };
    enum class Trap : uint8_t { None, Ecall, Ebreak, IllegalInstruction, MisalignedTarget };

    struct MemoryOp {
        MemoryOpKind kind = MemoryOpKind::None;
        AccessWidth width = AccessWidth::Word;
        bool sign_extend = false;  // LB, LH
        uint32_t address = 0;      // rs1 + imm, wrapping modulo 2^32
        uint32_t store_value = 0;  // rs2 truncated to width
    };

    /**
     * The effects of one instruction, described but not applied. The caller
     * commits them: the functional simulator immediately, the pipeline at WB.
     *
     * Drivers must check trap before using next_pc. A trapping instruction has
     * no other effects (writes_rd is false, memory.kind is None) and next_pc is:
     *  - pc + 4 for Ecall, Ebreak and IllegalInstruction, so a driver that
     *    emulates the call can simply continue;
     *  - the offending target for MisalignedTarget, for error reporting.
     */
    struct ExecResult {
        bool writes_rd = false;     // also true when rd is x0; RegisterFile drops that write
        uint32_t rd_value = 0;      // loads: set by the caller via extend_load()
        MemoryOp memory;
        uint32_t next_pc = 0;
        bool branch_taken = false;  // taken branch, or any JAL/JALR
        Trap trap = Trap::None;
    };

    /**
     * Pure RV32I semantics: computes the effects of instr from its operand
     * values, without touching registers or memory. instr.pc supplies the PC.
     */
    ExecResult execute(const isa::DecodedInstr& instr, uint32_t rs1_value, uint32_t rs2_value);

    /**
     * Applies load semantics to the raw value Memory returned: keeps the low
     * width bytes, then sign-extends (LB/LH) or zero-extends (LBU/LHU).
     * Called by whoever performs the load (functional commit, pipeline MEM
     * stage), because execute() never sees the loaded value.
     */
    uint32_t extend_load(uint32_t raw_value, AccessWidth width, bool sign_extend);
}
