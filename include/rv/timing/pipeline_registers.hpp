#pragma once
#include <cstdint>
#include <optional>

#include "rv/arch/execute.hpp"
#include "rv/isa/instruction.hpp"
#include "rv/mem/memory.hpp"

// Pipeline registers of the five-stage pipeline. valid == false is a bubble.
//
// A fetch fault travels down the pipeline as a token: valid, fetch_fault set,
// and instr a default ILLEGAL record whose pc is the faulting fetch address
// (all register fields 0, so it never stalls or is stalled). It is not
// decoded, executed or sent to memory, and stops the run only if it reaches WB.
namespace rv::timing {
    struct IfId {
        bool valid = false;
        uint32_t pc = 0;
        uint32_t raw = 0;
        uint32_t predicted_next_pc = 0;  // chosen in IF; checked in EX
        std::optional<mem::MemoryFault> fetch_fault;
    };

    struct IdEx {
        bool valid = false;
        isa::DecodedInstr instr;
        uint32_t rs1_value = 0;
        uint32_t rs2_value = 0;
        uint32_t predicted_next_pc = 0;
        std::optional<mem::MemoryFault> fetch_fault;
    };

    struct ExMem {
        bool valid = false;
        isa::DecodedInstr instr;
        arch::ExecResult result;
        bool mispredicted = false;  // resolved next PC differs from the prediction
        std::optional<mem::MemoryFault> fetch_fault;
    };

    struct MemWb {
        bool valid = false;
        isa::DecodedInstr instr;
        arch::ExecResult result;  // rd_value already extended for loads
        bool mispredicted = false;
        std::optional<mem::MemoryFault> fetch_fault;
        std::optional<mem::MemoryFault> load_fault;
    };

    struct PipelineState {
        IfId if_id;
        IdEx id_ex;
        ExMem ex_mem;
        MemWb mem_wb;
        uint32_t fetch_pc = 0;         // next address IF fetches (speculative)
        bool fetch_suspended = false;  // after a fetch fault, until a redirect
    };
}
