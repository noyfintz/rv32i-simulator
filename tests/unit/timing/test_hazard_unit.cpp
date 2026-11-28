#include <gtest/gtest.h>
#include "rv/timing/hazard_unit.hpp"

#include <cstdint>
#include <stdexcept>

using namespace rv::timing;
using rv::isa::DecodedInstr;
using rv::isa::Op;

namespace {
    DecodedInstr instruction(const Op op, const uint32_t rd, const uint32_t rs1 = 0,
                             const uint32_t rs2 = 0) {
        DecodedInstr instr;
        instr.op = op;
        instr.rd = rd;
        instr.rs1 = rs1;
        instr.rs2 = rs2;
        return instr;
    }

    ExMem ex_mem_writing(const uint32_t rd, const uint32_t value, const bool is_load = false) {
        ExMem entry;
        entry.valid = true;
        entry.instr = instruction(is_load ? Op::LW : Op::ADDI, rd);
        entry.result.writes_rd = true;
        entry.result.rd_value = value;
        if (is_load) {
            entry.result.memory.kind = rv::arch::MemoryOpKind::Load;
        }
        return entry;
    }

    MemWb mem_wb_writing(const uint32_t rd, const uint32_t value) {
        MemWb entry;
        entry.valid = true;
        entry.instr = instruction(Op::ADDI, rd);
        entry.result.writes_rd = true;
        entry.result.rd_value = value;
        return entry;
    }

    IdEx id_ex_holding(const DecodedInstr& instr) {
        IdEx entry;
        entry.valid = true;
        entry.instr = instr;
        return entry;
    }

    rv::mem::MemoryFault some_fault() {
        return rv::mem::MemoryFault(0, 4, rv::mem::AccessType::Load,
                                    rv::mem::FaultReason::OutOfBounds);
    }

    const ExMem NO_EX_MEM{};
    const MemWb NO_MEM_WB{};
}

// --- forward_source ---------------------------------------------------------------

TEST(HazardUnitTest, NoProducerReadsTheRegisterFile) {
    EXPECT_EQ(forward_source(5, NO_EX_MEM, NO_MEM_WB), ForwardSource::RegisterFile);
    EXPECT_EQ(forward_source(5, ex_mem_writing(6, 1), mem_wb_writing(7, 2)),
              ForwardSource::RegisterFile);
}

TEST(HazardUnitTest, ForwardsFromExMem) {
    EXPECT_EQ(forward_source(5, ex_mem_writing(5, 1), NO_MEM_WB), ForwardSource::ExMem);
}

TEST(HazardUnitTest, ForwardsFromMemWb) {
    EXPECT_EQ(forward_source(5, NO_EX_MEM, mem_wb_writing(5, 2)), ForwardSource::MemWb);
}

TEST(HazardUnitTest, ExMemTakesPriorityOverMemWb) {
    EXPECT_EQ(forward_source(5, ex_mem_writing(5, 1), mem_wb_writing(5, 2)),
              ForwardSource::ExMem);
}

TEST(HazardUnitTest, NeverForwardsX0) {
    EXPECT_EQ(forward_source(0, ex_mem_writing(0, 1), mem_wb_writing(0, 2)),
              ForwardSource::RegisterFile);
}

TEST(HazardUnitTest, IgnoresEntriesThatDoNotProduceAValue) {
    ExMem store = ex_mem_writing(5, 1);
    store.result.writes_rd = false;
    MemWb bubble = mem_wb_writing(5, 2);
    bubble.valid = false;
    EXPECT_EQ(forward_source(5, store, bubble), ForwardSource::RegisterFile);

    ExMem token = ex_mem_writing(5, 1);
    token.fetch_fault = some_fault();
    MemWb faulted_load = mem_wb_writing(5, 2);
    faulted_load.load_fault = some_fault();
    EXPECT_EQ(forward_source(5, token, faulted_load), ForwardSource::RegisterFile);
}

TEST(HazardUnitTest, PendingLoadInExMemNeverFallsBackToAnOlderValue) {
    const ExMem pending_load = ex_mem_writing(5, 0, /*is_load=*/true);
    EXPECT_THROW(forward_source(5, pending_load, mem_wb_writing(5, 2)), std::logic_error);
    EXPECT_THROW(forward_source(5, pending_load, NO_MEM_WB), std::logic_error);
}

TEST(HazardUnitTest, PendingLoadToAnotherRegisterDoesNotBlockMemWb) {
    const ExMem pending_load = ex_mem_writing(6, 0, /*is_load=*/true);
    EXPECT_EQ(forward_source(5, pending_load, mem_wb_writing(5, 2)), ForwardSource::MemWb);
}

TEST(HazardUnitTest, ForwardedOperandSelectsTheSourceValue) {
    const ExMem ex_mem = ex_mem_writing(5, 111);
    const MemWb mem_wb = mem_wb_writing(5, 222);
    EXPECT_EQ(forwarded_operand(ForwardSource::RegisterFile, 333, ex_mem, mem_wb), 333u);
    EXPECT_EQ(forwarded_operand(ForwardSource::ExMem, 333, ex_mem, mem_wb), 111u);
    EXPECT_EQ(forwarded_operand(ForwardSource::MemWb, 333, ex_mem, mem_wb), 222u);
}

// --- Stall decisions --------------------------------------------------------------

TEST(HazardUnitTest, LoadUseHazardWhenTheLoadInIdExProducesAnOperand) {
    const IdEx load_to_x5 = id_ex_holding(instruction(Op::LW, 5));
    EXPECT_TRUE(load_use_hazard(instruction(Op::ADD, 1, 5, 6), load_to_x5));
    EXPECT_TRUE(load_use_hazard(instruction(Op::SW, 0, 2, 5), load_to_x5));  // store data
    EXPECT_TRUE(load_use_hazard(instruction(Op::BEQ, 0, 5, 0), load_to_x5));
    EXPECT_TRUE(load_use_hazard(instruction(Op::JALR, 1, 5), load_to_x5));
}

TEST(HazardUnitTest, NoLoadUseHazardOtherwise) {
    const DecodedInstr reads_x5 = instruction(Op::ADD, 1, 5, 6);
    EXPECT_FALSE(load_use_hazard(reads_x5, id_ex_holding(instruction(Op::ADDI, 5))));
    EXPECT_FALSE(load_use_hazard(reads_x5, id_ex_holding(instruction(Op::LW, 7))));
    EXPECT_FALSE(load_use_hazard(instruction(Op::ADD, 1, 0, 0),
                                 id_ex_holding(instruction(Op::LW, 0))));
    IdEx bubble = id_ex_holding(instruction(Op::LW, 5));
    bubble.valid = false;
    EXPECT_FALSE(load_use_hazard(reads_x5, bubble));
}

TEST(HazardUnitTest, InterlockWaitsForProducersInIdExAndExMem) {
    const DecodedInstr reads_x5 = instruction(Op::ADD, 1, 5, 6);
    EXPECT_TRUE(interlock_hazard(reads_x5, id_ex_holding(instruction(Op::ADDI, 5)), NO_EX_MEM));
    EXPECT_TRUE(interlock_hazard(reads_x5, IdEx{}, ex_mem_writing(6, 1)));
    EXPECT_FALSE(interlock_hazard(reads_x5, IdEx{}, NO_EX_MEM));
    EXPECT_FALSE(interlock_hazard(instruction(Op::ADD, 1, 0, 0),
                                  id_ex_holding(instruction(Op::ADDI, 0)), ex_mem_writing(0, 1)));
}
