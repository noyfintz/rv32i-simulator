#pragma once
#include <cstdint>

#include "rv/isa/instruction.hpp"
#include "rv/timing/pipeline_registers.hpp"

// Stateless hazard logic of the five-stage pipeline: operand forwarding into
// EX and the stall decisions made in ID. Pure functions of the current
// pipeline registers.
//
// A pipeline register entry "writes register r" when it is valid, is not a
// fetch-fault token, has result.writes_rd set and instr.rd == r != 0.
namespace rv::timing {
    enum class ForwardSource : uint8_t { RegisterFile, ExMem, MemWb };

    // Source of register reg for the instruction in EX. EX/MEM (one
    // instruction ahead) takes priority over MEM/WB (two ahead); x0 always
    // reads the register file. A load in EX/MEM that writes reg has no value
    // yet: the load-use stall must have prevented this, so it throws
    // std::logic_error rather than fall back to an older value.
    ForwardSource forward_source(uint32_t reg, const ExMem& ex_mem, const MemWb& mem_wb);

    uint32_t forwarded_operand(ForwardSource source, uint32_t register_file_value,
                               const ExMem& ex_mem, const MemWb& mem_wb);

    // With forwarding: the instruction in ID must wait one cycle because the
    // load in ID/EX produces one of its source registers.
    bool load_use_hazard(const isa::DecodedInstr& consumer, const IdEx& id_ex);

    // Without forwarding: the instruction in ID must wait while a producer of
    // one of its source registers is in ID/EX or EX/MEM.
    bool interlock_hazard(const isa::DecodedInstr& consumer, const IdEx& id_ex,
                          const ExMem& ex_mem);
}
