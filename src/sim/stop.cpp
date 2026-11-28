#include "rv/sim/stop.hpp"

#include <cstdio>

namespace rv::sim {
    namespace {
        std::string fault_detail(const StopInfo& stop) {
            return stop.memory_fault ? std::string(": ") + stop.memory_fault->what() : "";
        }
    }

    std::string describe(const StopInfo& stop) {
        char message[128] = "";
        switch (stop.reason) {
            case StopReason::Exit:
                std::snprintf(message, sizeof(message), "exited with code %u",
                              static_cast<unsigned>(stop.exit_code));
                break;
            case StopReason::Breakpoint:
                std::snprintf(message, sizeof(message), "breakpoint at pc 0x%08x",
                              static_cast<unsigned>(stop.pc));
                break;
            case StopReason::IllegalInstruction:
                std::snprintf(message, sizeof(message), "illegal instruction 0x%08x at pc 0x%08x",
                              static_cast<unsigned>(stop.raw_instruction),
                              static_cast<unsigned>(stop.pc));
                break;
            case StopReason::MisalignedTarget:
                std::snprintf(message, sizeof(message),
                              "misaligned jump target 0x%08x at pc 0x%08x",
                              static_cast<unsigned>(stop.trap_value),
                              static_cast<unsigned>(stop.pc));
                break;
            case StopReason::FetchFault:
                std::snprintf(message, sizeof(message), "instruction fetch fault at pc 0x%08x",
                              static_cast<unsigned>(stop.pc));
                break;
            case StopReason::MemoryFault:
                std::snprintf(message, sizeof(message),
                              "memory fault at pc 0x%08x (instruction 0x%08x)",
                              static_cast<unsigned>(stop.pc),
                              static_cast<unsigned>(stop.raw_instruction));
                break;
            case StopReason::UnknownSyscall:
                std::snprintf(message, sizeof(message), "unknown syscall %u at pc 0x%08x",
                              static_cast<unsigned>(stop.trap_value),
                              static_cast<unsigned>(stop.pc));
                break;
            case StopReason::InstructionLimit:
                std::snprintf(message, sizeof(message), "instruction limit reached at pc 0x%08x",
                              static_cast<unsigned>(stop.pc));
                break;
        }
        return message + fault_detail(stop);
    }
}
