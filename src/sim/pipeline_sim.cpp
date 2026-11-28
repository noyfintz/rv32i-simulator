#include "rv/sim/pipeline_sim.hpp"

#include "rv/arch/execute.hpp"
#include "rv/isa/decoder.hpp"
#include "rv/sim/environment.hpp"
#include "rv/sim/memory_access.hpp"

namespace rv::sim {
    namespace {
        constexpr uint32_t SP = 2;

        timing::IfId fetch_stage(const mem::Memory& memory, const uint32_t fetch_pc) {
            timing::IfId fetched;
            fetched.valid = true;
            fetched.pc = fetch_pc;
            fetched.raw = memory.load32(fetch_pc);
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
            decoded.instr = isa::Decoder::decode(fetched.raw, fetched.pc);
            decoded.rs1_value = registers.read(decoded.instr.rs1);
            decoded.rs2_value = registers.read(decoded.instr.rs2);
            return decoded;
        }

        // Relies on decoder invariants: register fields an instruction does not
        // use are 0, and formats without rd have rd == 0, so x0 never creates a
        // dependency and nothing stalls on a field that is not read.
        bool depends_on(const isa::DecodedInstr& consumer, const isa::DecodedInstr& producer) {
            return producer.rd != 0 &&
                   (consumer.rs1 == producer.rd || consumer.rs2 == producer.rd);
        }

        // No forwarding: a consumer in ID waits while its producer is in EX or
        // MEM. A producer in WB needs no stall (WB writes before ID reads).
        bool must_stall(const isa::DecodedInstr& consumer, const timing::PipelineState& current) {
            return (current.id_ex.valid && depends_on(consumer, current.id_ex.instr)) ||
                   (current.ex_mem.valid && depends_on(consumer, current.ex_mem.instr));
        }

        timing::ExMem execute_stage(const timing::IdEx& decoded) {
            timing::ExMem executed;
            if (!decoded.valid) {
                return executed;
            }
            executed.valid = true;
            executed.instr = decoded.instr;
            executed.result = arch::execute(decoded.instr, decoded.rs1_value, decoded.rs2_value);
            return executed;
        }

        // Loads only; stores are committed in WB.
        timing::MemWb memory_stage(const timing::ExMem& executed, const mem::Memory& memory) {
            timing::MemWb accessed;
            if (!executed.valid) {
                return accessed;
            }
            accessed.valid = true;
            accessed.instr = executed.instr;
            accessed.result = executed.result;
            const arch::MemoryOp& access = executed.result.memory;
            if (access.kind == arch::MemoryOpKind::Load) {
                accessed.result.rd_value = arch::extend_load(perform_load(memory, access),
                                                             access.width, access.sign_extend);
            }
            return accessed;
        }
    }

    PipelineSim::PipelineSim(mem::Memory& memory, const uint32_t entry_pc)
        : memory_(memory), pc_(entry_pc) {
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
        next.ex_mem = execute_stage(current.id_ex);
        // Fetch predicts pc + 4. A resolved next PC that differs redirects fetch
        // and squashes the two younger instructions; that takes priority over a
        // stall of the (squashed) instruction in ID. A trapping instruction does
        // not redirect: it stops in WB before anything younger can commit.
        const timing::ExMem& resolved = next.ex_mem;
        if (resolved.valid && resolved.result.trap == arch::Trap::None &&
            resolved.result.next_pc != resolved.instr.pc + 4) {
            next.id_ex = timing::IdEx{};
            next.if_id = timing::IfId{};
            next.fetch_pc = resolved.result.next_pc;
            ++counters_.flushes;
            state_ = next;
            return std::nullopt;
        }

        next.id_ex = decode_stage(current.if_id, registers_);
        if (next.id_ex.valid && must_stall(next.id_ex.instr, current)) {
            // Hold IF/ID and the fetch PC; send a bubble into EX.
            next.id_ex = timing::IdEx{};
            next.if_id = current.if_id;
            next.fetch_pc = current.fetch_pc;
            ++counters_.stall_cycles;
        } else {
            next.if_id = fetch_stage(memory_, current.fetch_pc);
            next.fetch_pc = current.fetch_pc + 4;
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

    // The only stage with architectural side effects. A trapping instruction
    // stops the run here, so nothing younger can have committed anything.
    std::optional<StopInfo> PipelineSim::write_back(const timing::MemWb& retiring) {
        if (!retiring.valid) {
            return std::nullopt;
        }
        const arch::ExecResult& result = retiring.result;
        if (result.trap != arch::Trap::None) {
            return stop_for_trap(retiring.instr, result, registers_);
        }
        if (result.memory.kind == arch::MemoryOpKind::Store) {
            perform_store(memory_, result.memory);
        }
        if (result.writes_rd) {
            registers_.write(retiring.instr.rd, result.rd_value);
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
