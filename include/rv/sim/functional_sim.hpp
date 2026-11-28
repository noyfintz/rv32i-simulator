#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "rv/arch/register_file.hpp"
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

    // One-line, human-readable description of why the simulator stopped.
    std::string describe(const StopInfo& stop);

    /**
     * ISA-level reference simulator (the oracle for the pipeline): executes one
     * instruction at a time and commits it completely before the next.
     *
     * Precise-trap contract, which the pipelined simulator must reproduce:
     * an instruction that traps or faults does not retire and commits no
     * register, memory or PC change, and no younger instruction commits any
     * side effect. The state at a stop is therefore exactly the state after the
     * last retired instruction.
     *
     * The caller owns the memory (loads the program, inspects it afterwards)
     * and must keep it alive for the simulator's lifetime.
     */
    class FunctionalSim {
    public:
        static constexpr uint64_t DEFAULT_INSTRUCTION_LIMIT = 100'000'000;

        explicit FunctionalSim(mem::Memory& memory, uint32_t entry_pc = 0);

        // Executes one instruction. Returns nullopt if it retired, otherwise
        // why the simulator halted. Once halted, returns the same StopInfo
        // without executing anything.
        std::optional<StopInfo> step();

        // Steps until the program stops or instruction_limit more instructions
        // have retired in this call. Stopping at the limit does not halt the
        // simulator: run() can be called again to resume.
        StopInfo run(uint64_t instruction_limit = DEFAULT_INSTRUCTION_LIMIT);

        uint32_t pc() const { return pc_; }
        uint64_t instructions_retired() const { return instructions_retired_; }
        const arch::RegisterFile& registers() const { return registers_; }

    private:
        StopInfo halt(const StopInfo& stop);

        mem::Memory& memory_;
        arch::RegisterFile registers_;
        uint32_t pc_;
        uint64_t instructions_retired_ = 0;
        std::optional<StopInfo> halted_;
    };
}
