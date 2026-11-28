#include "rv/timing/hazard_unit.hpp"

#include <stdexcept>
#include <string>

namespace rv::timing {
    namespace {
        // Relies on decoder invariants: register fields an instruction does not
        // use are 0, and formats without rd have rd == 0, so x0 never creates a
        // dependency and nothing depends on a field that is not read.
        bool depends_on(const isa::DecodedInstr& consumer, const isa::DecodedInstr& producer) {
            return producer.rd != 0 &&
                   (consumer.rs1 == producer.rd || consumer.rs2 == producer.rd);
        }

        bool is_load(const isa::Op op) {
            switch (op) {
                case isa::Op::LB: case isa::Op::LH: case isa::Op::LW:
                case isa::Op::LBU: case isa::Op::LHU:
                    return true;
                default:
                    return false;
            }
        }

        bool writes_register(const bool valid, const bool is_fetch_fault_token,
                             const isa::DecodedInstr& instr, const arch::ExecResult& result,
                             const uint32_t reg) {
            return valid && !is_fetch_fault_token && result.writes_rd && instr.rd == reg;
        }
    }

    ForwardSource forward_source(const uint32_t reg, const ExMem& ex_mem, const MemWb& mem_wb) {
        if (reg == 0) {
            return ForwardSource::RegisterFile;
        }
        if (writes_register(ex_mem.valid, ex_mem.fetch_fault.has_value(), ex_mem.instr,
                            ex_mem.result, reg)) {
            if (ex_mem.result.memory.kind == arch::MemoryOpKind::Load) {
                throw std::logic_error("forward_source: load in EX/MEM has no value yet for x" +
                                       std::to_string(reg) + " (missing load-use stall)");
            }
            return ForwardSource::ExMem;
        }
        // A load-faulted entry stops the run in WB before EX runs this cycle;
        // it is excluded so it can never supply a value.
        if (!mem_wb.load_fault && writes_register(mem_wb.valid, mem_wb.fetch_fault.has_value(),
                                                  mem_wb.instr, mem_wb.result, reg)) {
            return ForwardSource::MemWb;
        }
        return ForwardSource::RegisterFile;
    }

    uint32_t forwarded_operand(const ForwardSource source, const uint32_t register_file_value,
                               const ExMem& ex_mem, const MemWb& mem_wb) {
        switch (source) {
            case ForwardSource::RegisterFile: return register_file_value;
            case ForwardSource::ExMem:        return ex_mem.result.rd_value;
            case ForwardSource::MemWb:        return mem_wb.result.rd_value;
        }
        throw std::logic_error("forwarded_operand: invalid ForwardSource");
    }

    bool load_use_hazard(const isa::DecodedInstr& consumer, const IdEx& id_ex) {
        return id_ex.valid && !id_ex.fetch_fault && is_load(id_ex.instr.op) &&
               depends_on(consumer, id_ex.instr);
    }

    bool interlock_hazard(const isa::DecodedInstr& consumer, const IdEx& id_ex,
                          const ExMem& ex_mem) {
        return (id_ex.valid && depends_on(consumer, id_ex.instr)) ||
               (ex_mem.valid && depends_on(consumer, ex_mem.instr));
    }
}
