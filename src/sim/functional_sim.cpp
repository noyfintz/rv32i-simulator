#include "rv/sim/functional_sim.hpp"

#include "rv/arch/execute.hpp"
#include "rv/isa/decoder.hpp"
#include "rv/sim/environment.hpp"
#include "rv/sim/memory_access.hpp"

namespace rv::sim {
    namespace {
        constexpr uint32_t SP = 2;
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
}
