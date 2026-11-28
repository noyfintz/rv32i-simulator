#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "rv/mem/memory.hpp"

namespace rv::sim {
    enum class StopReason : uint8_t {
        Exit, Breakpoint, IllegalInstruction, MisalignedTarget,
        FetchFault, MemoryFault, UnknownSyscall, InstructionLimit
    };

    struct StopInfo {
        StopReason reason = StopReason::InstructionLimit;
        uint32_t pc = 0;               // the stopping instruction, which did not execute
        uint32_t raw_instruction = 0;  // 0 for FetchFault and InstructionLimit (nothing fetched)
        uint32_t exit_code = 0;        // Exit: the full a0 value
        uint32_t trap_value = 0;       // MisalignedTarget: the target; UnknownSyscall: a7
        std::optional<mem::MemoryFault> memory_fault;  // FetchFault, MemoryFault
    };

    // One-line description of why the simulator stopped.
    std::string describe(const StopInfo& stop);
}
