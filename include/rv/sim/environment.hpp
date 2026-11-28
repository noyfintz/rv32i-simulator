#pragma once
#include <cstddef>
#include <cstdint>

#include "rv/arch/execute.hpp"
#include "rv/arch/register_file.hpp"
#include "rv/isa/instruction.hpp"
#include "rv/mem/memory.hpp"
#include "rv/sim/stop.hpp"

// Execution-environment policy shared by all simulators: initial register
// state and what a trap or fault means for the run.
namespace rv::sim {
    // Top of memory rounded down to 16 bytes (psABI stack alignment). A full
    // 4 GiB memory wraps to 0, which still works: the first push pre-decrements
    // sp to 0xFFFFFFF0.
    uint32_t initial_stack_pointer(std::size_t memory_size);

    // Stop for a trap reported by execute(). ECALL: a7 == 93 exits with a0;
    // any other a7 is an unknown syscall. registers must hold the architectural
    // state before the trapping instruction.
    StopInfo stop_for_trap(const isa::DecodedInstr& instr, const arch::ExecResult& result,
                           const arch::RegisterFile& registers);

    StopInfo stop_for_fault(StopReason reason, uint32_t pc, uint32_t raw_instruction,
                            const mem::MemoryFault& fault);
}
