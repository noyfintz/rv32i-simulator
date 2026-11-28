#include "rv/sim/environment.hpp"

namespace rv::sim {
    namespace {
        constexpr uint32_t A0 = 10;
        constexpr uint32_t A7 = 17;
        constexpr uint32_t SYSCALL_EXIT = 93;
    }

    uint32_t initial_stack_pointer(const std::size_t memory_size) {
        return static_cast<uint32_t>(memory_size & ~std::size_t{15});
    }

    StopInfo stop_for_trap(const isa::DecodedInstr& instr, const arch::ExecResult& result,
                           const arch::RegisterFile& registers) {
        StopInfo stop;
        stop.pc = instr.pc;
        stop.raw_instruction = instr.raw;
        switch (result.trap) {
            case arch::Trap::Ecall:
                if (registers.read(A7) == SYSCALL_EXIT) {
                    stop.reason = StopReason::Exit;
                    stop.exit_code = registers.read(A0);
                } else {
                    stop.reason = StopReason::UnknownSyscall;
                    stop.trap_value = registers.read(A7);
                }
                break;
            case arch::Trap::Ebreak:
                stop.reason = StopReason::Breakpoint;
                break;
            case arch::Trap::IllegalInstruction:
                stop.reason = StopReason::IllegalInstruction;
                break;
            case arch::Trap::MisalignedTarget:
                stop.reason = StopReason::MisalignedTarget;
                stop.trap_value = result.next_pc;
                break;
            case arch::Trap::None:
                break;
        }
        return stop;
    }

    StopInfo stop_for_fault(const StopReason reason, const uint32_t pc,
                            const uint32_t raw_instruction, const mem::MemoryFault& fault) {
        StopInfo stop;
        stop.reason = reason;
        stop.pc = pc;
        stop.raw_instruction = raw_instruction;
        stop.memory_fault = fault;
        return stop;
    }
}
