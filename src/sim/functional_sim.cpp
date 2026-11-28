#include "rv/sim/functional_sim.hpp"

#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <string>

#include "rv/arch/execute.hpp"
#include "rv/isa/decoder.hpp"

namespace rv::sim {
    namespace {
        constexpr uint32_t SP = 2;
        constexpr uint32_t A0 = 10;
        constexpr uint32_t A7 = 17;
        constexpr uint32_t SYSCALL_EXIT = 93;

        // The psABI requires a 16-byte aligned stack. For a full 4 GiB memory
        // the top (2^32) wraps to 0, which still works: the first push
        // pre-decrements sp to 0xFFFFFFF0.
        uint32_t initial_stack_pointer(const std::size_t memory_size) {
            return static_cast<uint32_t>(memory_size & ~std::size_t{15});
        }

        // An invalid width is a simulator bug, not a guest fault: it throws
        // std::logic_error (never MemoryFault, so step() does not report it as
        // a guest stop) and stays active in Release builds, unlike assert.
        [[noreturn]] void throw_invalid_width(const char* operation,
                                              const arch::AccessWidth width) {
            throw std::logic_error(std::string(operation) + ": invalid AccessWidth " +
                                   std::to_string(static_cast<unsigned>(width)));
        }

        // The switches stay default-less so -Wswitch flags any new AccessWidth.
        uint32_t perform_load(const mem::Memory& memory, const arch::MemoryOp& load) {
            switch (load.width) {
                case arch::AccessWidth::Byte: return memory.load8(load.address);
                case arch::AccessWidth::Half: return memory.load16(load.address);
                case arch::AccessWidth::Word: return memory.load32(load.address);
            }
            throw_invalid_width("perform_load", load.width);
        }

        void perform_store(mem::Memory& memory, const arch::MemoryOp& store) {
            switch (store.width) {
                case arch::AccessWidth::Byte:
                    memory.store8(store.address, static_cast<uint8_t>(store.store_value));
                    return;
                case arch::AccessWidth::Half:
                    memory.store16(store.address, static_cast<uint16_t>(store.store_value));
                    return;
                case arch::AccessWidth::Word:
                    memory.store32(store.address, store.store_value);
                    return;
            }
            throw_invalid_width("perform_store", store.width);
        }

        // System call handling belongs to the execution environment,
        // independent of instruction semantics.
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

        std::string fault_detail(const StopInfo& stop) {
            return stop.memory_fault ? std::string(": ") + stop.memory_fault->what() : "";
        }
    }

    FunctionalSim::FunctionalSim(mem::Memory& memory, const uint32_t entry_pc)
        : memory_(memory), pc_(entry_pc) {
        registers_.write(SP, initial_stack_pointer(memory.size()));
    }

    // Commit order: trap check, then memory, then rd, then PC. A trap stops
    // before anything is committed, and the memory access comes before the
    // register write so a faulting load cannot change rd. Memory validates
    // every access before writing, so a faulting store changes nothing either.
    //
    // MemoryFault is a guest error raised as an exception by Memory; it is
    // caught only here and turned into a StopInfo, so callers (and the
    // differential test) compare outcomes by value.
    std::optional<StopInfo> FunctionalSim::step() {
        if (halted_) {
            return halted_;
        }

        uint32_t raw = 0;
        try {
            raw = memory_.load32(pc_);
        } catch (const mem::MemoryFault& fault) {
            return halt(stop_for_fault(StopReason::FetchFault, pc_, 0, fault));
        }

        const isa::DecodedInstr instr = isa::Decoder::decode(raw, pc_);
        arch::ExecResult result =
            arch::execute(instr, registers_.read(instr.rs1), registers_.read(instr.rs2));

        if (result.trap != arch::Trap::None) {
            return halt(stop_for_trap(instr, result, registers_));
        }

        try {
            if (result.memory.kind == arch::MemoryOpKind::Load) {
                result.rd_value =
                    arch::extend_load(perform_load(memory_, result.memory), result.memory.width,
                                      result.memory.sign_extend);
            } else if (result.memory.kind == arch::MemoryOpKind::Store) {
                perform_store(memory_, result.memory);
            }
        } catch (const mem::MemoryFault& fault) {
            return halt(stop_for_fault(StopReason::MemoryFault, instr.pc, instr.raw, fault));
        }

        if (result.writes_rd) {
            registers_.write(instr.rd, result.rd_value);
        }
        pc_ = result.next_pc;
        ++instructions_retired_;
        return std::nullopt;
    }

    StopInfo FunctionalSim::run(const uint64_t instruction_limit) {
        if (halted_) {
            return *halted_;
        }
        for (uint64_t executed = 0; executed < instruction_limit; ++executed) {
            if (const std::optional<StopInfo> stop = step()) {
                return *stop;
            }
        }
        StopInfo limit_reached;
        limit_reached.reason = StopReason::InstructionLimit;
        limit_reached.pc = pc_;
        return limit_reached;
    }

    StopInfo FunctionalSim::halt(const StopInfo& stop) {
        halted_ = stop;
        return stop;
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
