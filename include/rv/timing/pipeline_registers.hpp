#pragma once
#include <cstdint>

#include "rv/arch/execute.hpp"
#include "rv/isa/instruction.hpp"

// Pipeline registers of the five-stage pipeline. valid == false is a bubble.
namespace rv::timing {
    struct IfId {
        bool valid = false;
        uint32_t pc = 0;
        uint32_t raw = 0;
    };

    struct IdEx {
        bool valid = false;
        isa::DecodedInstr instr;
        uint32_t rs1_value = 0;
        uint32_t rs2_value = 0;
    };

    struct ExMem {
        bool valid = false;
        isa::DecodedInstr instr;
        arch::ExecResult result;
    };

    struct MemWb {
        bool valid = false;
        isa::DecodedInstr instr;
        arch::ExecResult result;  // rd_value already extended for loads
    };

    struct PipelineState {
        IfId if_id;
        IdEx id_ex;
        ExMem ex_mem;
        MemWb mem_wb;
        uint32_t fetch_pc = 0;  // next address IF fetches (speculative)
    };
}
