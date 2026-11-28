#include "rv/sim/pipeline_sim.hpp"

#include "rv/arch/execute.hpp"
#include "rv/isa/decoder.hpp"
#include "rv/sim/environment.hpp"
#include "rv/sim/memory_access.hpp"
#include "rv/timing/hazard_unit.hpp"

namespace rv::sim {
    namespace {
        constexpr uint32_t SP = 2;

        // A faulting fetch produces a token instead of throwing: the fetch may
        // be on the wrong path, so the fault must only act if it reaches WB.
        timing::IfId fetch_stage(const mem::Memory& memory, const uint32_t fetch_pc) {
            timing::IfId fetched;
            fetched.valid = true;
            fetched.pc = fetch_pc;
            try {
                fetched.raw = memory.load32(fetch_pc);
            } catch (const mem::MemoryFault& fault) {
                fetched.fetch_fault = fault;
            }
            return fetched;
        }

        // Runs after WB in the same cycle, so it reads values written back this cycle.
        timing::IdEx decode_stage(const timing::IfId& fetched,
                                  const arch::RegisterFile& registers) {
            timing::IdEx decoded;
            if (!fetched.valid) {
                return decoded;
            }
            decoded.valid = true;
            if (fetched.fetch_fault) {
                decoded.instr.pc = fetched.pc;  // token: default ILLEGAL record, no registers
                decoded.fetch_fault = fetched.fetch_fault;
                return decoded;
            }
            decoded.instr = isa::Decoder::decode(fetched.raw, fetched.pc);
            decoded.rs1_value = registers.read(decoded.instr.rs1);
            decoded.rs2_value = registers.read(decoded.instr.rs2);
            return decoded;
        }

        // With forwarding, each operand read in ID is replaced by the newer
        // value in EX/MEM or MEM/WB when one of them produces that register.
        timing::ExMem execute_stage(const timing::IdEx& decoded, const timing::ExMem& ex_mem,
                                    const timing::MemWb& mem_wb, const bool forwarding) {
            timing::ExMem executed;
            if (!decoded.valid) {
                return executed;
            }
            executed.valid = true;
            executed.instr = decoded.instr;
            executed.fetch_fault = decoded.fetch_fault;
            if (decoded.fetch_fault) {
                return executed;
            }
            uint32_t rs1_value = decoded.rs1_value;
            uint32_t rs2_value = decoded.rs2_value;
            if (forwarding) {
                rs1_value = timing::forwarded_operand(
                    timing::forward_source(decoded.instr.rs1, ex_mem, mem_wb), rs1_value, ex_mem,
                    mem_wb);
                rs2_value = timing::forwarded_operand(
                    timing::forward_source(decoded.instr.rs2, ex_mem, mem_wb), rs2_value, ex_mem,
                    mem_wb);
            }
            executed.result = arch::execute(decoded.instr, rs1_value, rs2_value);
            return executed;
        }

        // Loads only; stores are committed in WB. A load fault is recorded and
        // acts in WB, in program order.
        timing::MemWb memory_stage(const timing::ExMem& executed, const mem::Memory& memory) {
            timing::MemWb accessed;
            if (!executed.valid) {
                return accessed;
            }
            accessed.valid = true;
            accessed.instr = executed.instr;
            accessed.result = executed.result;
            accessed.fetch_fault = executed.fetch_fault;
            const arch::MemoryOp& access = executed.result.memory;
            if (!executed.fetch_fault && access.kind == arch::MemoryOpKind::Load) {
                try {
                    accessed.result.rd_value = arch::extend_load(
                        perform_load(memory, access), access.width, access.sign_extend);
                } catch (const mem::MemoryFault& fault) {
                    accessed.load_fault = fault;
                }
            }
            return accessed;
        }

        // Fetch predicts pc + 4; an executed instruction whose next PC differs
        // redirects fetch. Fetch-fault tokens and trapping instructions never
        // redirect: they stop in WB before anything younger can commit.
        bool redirects(const timing::ExMem& resolved) {
            return resolved.valid && !resolved.fetch_fault &&
                   resolved.result.trap == arch::Trap::None &&
                   resolved.result.next_pc != resolved.instr.pc + 4;
        }
    }

    PipelineSim::PipelineSim(mem::Memory& memory, const uint32_t entry_pc,
                             const PipelineConfig config)
        : memory_(memory), config_(config), pc_(entry_pc) {
        registers_.write(SP, initial_stack_pointer(memory.size()));
        state_.fetch_pc = entry_pc;
    }

    // Stages are evaluated back to front; each reads only the current
    // registers (state_) and builds the next ones. On a stop the cycle is
    // counted but the pipeline registers are left as they were.
    std::optional<StopInfo> PipelineSim::step_cycle() {
        if (halted_) {
            return halted_;
        }
        ++counters_.cycles;

        const timing::PipelineState& current = state_;
        if (const std::optional<StopInfo> stop = write_back(current.mem_wb)) {
            return halt(*stop);
        }

        timing::PipelineState next;
        next.mem_wb = memory_stage(current.ex_mem, memory_);
        next.ex_mem =
            execute_stage(current.id_ex, current.ex_mem, current.mem_wb, config_.forwarding);

        // A redirect squashes the two younger instructions (in ID and being
        // fetched), including a stalled one or a fetch-fault token, and resumes
        // fetching at the resolved target.
        if (redirects(next.ex_mem)) {
            next.fetch_pc = next.ex_mem.result.next_pc;
            next.fetch_suspended = false;
            ++counters_.flushes;
            state_ = next;
            return std::nullopt;
        }

        next.id_ex = decode_stage(current.if_id, registers_);
        next.fetch_suspended = current.fetch_suspended;
        const bool stall =
            next.id_ex.valid &&
            (config_.forwarding
                 ? timing::load_use_hazard(next.id_ex.instr, current.id_ex)
                 : timing::interlock_hazard(next.id_ex.instr, current.id_ex, current.ex_mem));
        if (stall) {
            // Hold IF/ID and the fetch PC; send a bubble into EX.
            next.id_ex = timing::IdEx{};
            next.if_id = current.if_id;
            next.fetch_pc = current.fetch_pc;
            ++counters_.stall_cycles;
        } else if (current.fetch_suspended) {
            // One token per fault: fetch stays idle until a redirect.
            next.fetch_pc = current.fetch_pc;
        } else {
            next.if_id = fetch_stage(memory_, current.fetch_pc);
            next.fetch_suspended = next.if_id.fetch_fault.has_value();
            next.fetch_pc = next.fetch_suspended ? current.fetch_pc : current.fetch_pc + 4;
        }

        state_ = next;
        return std::nullopt;
    }

    StopInfo PipelineSim::run(const uint64_t instruction_limit) {
        if (halted_) {
            return *halted_;
        }
        const uint64_t retired_at_start = instructions_retired_;
        while (instructions_retired_ - retired_at_start < instruction_limit) {
            if (const std::optional<StopInfo> stop = step_cycle()) {
                return *stop;
            }
        }
        StopInfo limit_reached;
        limit_reached.reason = StopReason::InstructionLimit;
        limit_reached.pc = pc_;
        return limit_reached;
    }

    // The only stage with architectural side effects. Faults and traps stop
    // the run here, in program order, before anything younger commits. A
    // faulting store changes nothing (Memory validates before writing).
    std::optional<StopInfo> PipelineSim::write_back(const timing::MemWb& retiring) {
        if (!retiring.valid) {
            return std::nullopt;
        }
        const isa::DecodedInstr& instr = retiring.instr;
        const arch::ExecResult& result = retiring.result;
        if (retiring.fetch_fault) {
            return stop_for_fault(StopReason::FetchFault, instr.pc, 0, *retiring.fetch_fault);
        }
        if (retiring.load_fault) {
            return stop_for_fault(StopReason::MemoryFault, instr.pc, instr.raw,
                                  *retiring.load_fault);
        }
        if (result.trap != arch::Trap::None) {
            return stop_for_trap(instr, result, registers_);
        }
        if (result.memory.kind == arch::MemoryOpKind::Store) {
            try {
                perform_store(memory_, result.memory);
            } catch (const mem::MemoryFault& fault) {
                return stop_for_fault(StopReason::MemoryFault, instr.pc, instr.raw, fault);
            }
        }
        if (result.writes_rd) {
            registers_.write(instr.rd, result.rd_value);
        }
        pc_ = result.next_pc;
        ++instructions_retired_;
        return std::nullopt;
    }

    StopInfo PipelineSim::halt(const StopInfo& stop) {
        halted_ = stop;
        return stop;
    }
}
