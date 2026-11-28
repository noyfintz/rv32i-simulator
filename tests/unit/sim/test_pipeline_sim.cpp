#include <gtest/gtest.h>
#include "rv/sim/pipeline_sim.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "../../support/test_programs.hpp"
#include "rv/predict/not_taken_predictor.hpp"

using namespace rv::sim;
using namespace rv::test::programs;
using rv::mem::Memory;

namespace {
    constexpr uint32_t SP = 2;
    constexpr uint32_t A0 = 10;

    // The merged baseline: wait in ID until the producer writes back.
    const PipelineConfig WITHOUT_FORWARDING{/*forwarding=*/false};

    void load_program(Memory& memory, const std::vector<uint32_t>& program,
                      const uint32_t start_address = 0) {
        uint32_t address = start_address;
        for (const uint32_t word : program) {
            memory.store32(address, word);
            address += 4;
        }
    }

    // Bounded execution: a deadlocked pipeline fails the test instead of hanging.
    std::optional<StopInfo> run_cycles(PipelineSim& sim, const uint64_t max_cycles) {
        for (uint64_t cycle = 0; cycle < max_cycles; ++cycle) {
            if (std::optional<StopInfo> stop = sim.step_cycle()) {
                return stop;
            }
        }
        return std::nullopt;
    }

    void expect_same_fault(const std::optional<rv::mem::MemoryFault>& left,
                           const std::optional<rv::mem::MemoryFault>& right) {
        ASSERT_EQ(left.has_value(), right.has_value());
        if (left) {
            EXPECT_EQ(left->address(), right->address());
            EXPECT_EQ(left->size(), right->size());
            EXPECT_EQ(left->access(), right->access());
            EXPECT_EQ(left->reason(), right->reason());
        }
    }

    void expect_same_instr(const rv::isa::DecodedInstr& left, const rv::isa::DecodedInstr& right) {
        EXPECT_EQ(left.raw, right.raw);
        EXPECT_EQ(left.pc, right.pc);
        EXPECT_EQ(left.op, right.op);
        EXPECT_EQ(left.fmt, right.fmt);
        EXPECT_EQ(left.rd, right.rd);
        EXPECT_EQ(left.rs1, right.rs1);
        EXPECT_EQ(left.rs2, right.rs2);
        EXPECT_EQ(left.imm, right.imm);
    }

    void expect_same_result(const rv::arch::ExecResult& left, const rv::arch::ExecResult& right) {
        EXPECT_EQ(left.writes_rd, right.writes_rd);
        EXPECT_EQ(left.rd_value, right.rd_value);
        EXPECT_EQ(left.memory.kind, right.memory.kind);
        EXPECT_EQ(left.memory.width, right.memory.width);
        EXPECT_EQ(left.memory.sign_extend, right.memory.sign_extend);
        EXPECT_EQ(left.memory.address, right.memory.address);
        EXPECT_EQ(left.memory.store_value, right.memory.store_value);
        EXPECT_EQ(left.next_pc, right.next_pc);
        EXPECT_EQ(left.branch_taken, right.branch_taken);
        EXPECT_EQ(left.trap, right.trap);
    }

    // Compares every field of every pipeline register, plus fetch_pc and
    // fetch_suspended.
    void expect_same_latches(const PipelineSim& a, const PipelineSim& b) {
        const rv::timing::PipelineState& left = a.state();
        const rv::timing::PipelineState& right = b.state();
        EXPECT_EQ(left.fetch_pc, right.fetch_pc);
        EXPECT_EQ(left.fetch_suspended, right.fetch_suspended);

        EXPECT_EQ(left.if_id.valid, right.if_id.valid);
        EXPECT_EQ(left.if_id.pc, right.if_id.pc);
        EXPECT_EQ(left.if_id.raw, right.if_id.raw);
        EXPECT_EQ(left.if_id.predicted_next_pc, right.if_id.predicted_next_pc);
        expect_same_fault(left.if_id.fetch_fault, right.if_id.fetch_fault);

        EXPECT_EQ(left.id_ex.valid, right.id_ex.valid);
        expect_same_instr(left.id_ex.instr, right.id_ex.instr);
        EXPECT_EQ(left.id_ex.rs1_value, right.id_ex.rs1_value);
        EXPECT_EQ(left.id_ex.rs2_value, right.id_ex.rs2_value);
        EXPECT_EQ(left.id_ex.predicted_next_pc, right.id_ex.predicted_next_pc);
        expect_same_fault(left.id_ex.fetch_fault, right.id_ex.fetch_fault);

        EXPECT_EQ(left.ex_mem.valid, right.ex_mem.valid);
        expect_same_instr(left.ex_mem.instr, right.ex_mem.instr);
        expect_same_result(left.ex_mem.result, right.ex_mem.result);
        EXPECT_EQ(left.ex_mem.mispredicted, right.ex_mem.mispredicted);
        expect_same_fault(left.ex_mem.fetch_fault, right.ex_mem.fetch_fault);

        EXPECT_EQ(left.mem_wb.valid, right.mem_wb.valid);
        expect_same_instr(left.mem_wb.instr, right.mem_wb.instr);
        expect_same_result(left.mem_wb.result, right.mem_wb.result);
        EXPECT_EQ(left.mem_wb.mispredicted, right.mem_wb.mispredicted);
        expect_same_fault(left.mem_wb.fetch_fault, right.mem_wb.fetch_fault);
        expect_same_fault(left.mem_wb.load_fault, right.mem_wb.load_fault);
    }

    void expect_same_architectural_state(const PipelineSim& a, const Memory& memory_a,
                                         const PipelineSim& b, const Memory& memory_b) {
        EXPECT_EQ(a.registers().values(), b.registers().values());
        EXPECT_TRUE(memory_a.bytes() == memory_b.bytes());
        EXPECT_EQ(a.pc(), b.pc());
        EXPECT_EQ(a.instructions_retired(), b.instructions_retired());
        EXPECT_EQ(a.counters().cycles, b.counters().cycles);
        EXPECT_EQ(a.counters().stall_cycles, b.counters().stall_cycles);
        EXPECT_EQ(a.counters().flushes, b.counters().flushes);
        EXPECT_EQ(a.counters().branches, b.counters().branches);
        EXPECT_EQ(a.counters().branch_mispredictions, b.counters().branch_mispredictions);
        EXPECT_EQ(a.counters().jumps, b.counters().jumps);
        EXPECT_EQ(a.counters().jump_mispredictions, b.counters().jump_mispredictions);
    }
}

// --- Fill and timing -------------------------------------------------------------

TEST(PipelineSimTest, StartsAtEntryWithStackPointerAtTopOfMemory) {
    Memory memory;
    const PipelineSim sim(memory, 0x200);
    EXPECT_EQ(sim.pc(), 0x200u);
    EXPECT_EQ(sim.state().fetch_pc, 0x200u);
    EXPECT_EQ(sim.registers().read(SP), 0x100000u);
    EXPECT_EQ(sim.instructions_retired(), 0u);
    EXPECT_EQ(sim.counters().cycles, 0u);
}

TEST(PipelineSimTest, FirstCycleFetchesTheEntryInstruction) {
    Memory memory;
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory);

    ASSERT_FALSE(sim.step_cycle().has_value());
    EXPECT_EQ(sim.counters().cycles, 1u);
    EXPECT_TRUE(sim.state().if_id.valid);
    EXPECT_EQ(sim.state().if_id.pc, 0u);
    EXPECT_EQ(sim.state().if_id.raw, ADDI_X1_X0_1);
    EXPECT_EQ(sim.state().fetch_pc, 4u);
    EXPECT_FALSE(sim.state().id_ex.valid);
    EXPECT_FALSE(sim.state().ex_mem.valid);
    EXPECT_FALSE(sim.state().mem_wb.valid);
}

TEST(PipelineSimTest, InstructionsAdvanceOneStagePerCycleAndRetireInCycleFive) {
    Memory memory;
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory);

    ASSERT_FALSE(run_cycles(sim, 4).has_value());
    EXPECT_EQ(sim.state().mem_wb.instr.pc, 0u);
    EXPECT_EQ(sim.state().ex_mem.instr.pc, 4u);
    EXPECT_EQ(sim.state().id_ex.instr.pc, 8u);
    EXPECT_EQ(sim.state().if_id.pc, 12u);
    EXPECT_EQ(sim.instructions_retired(), 0u);
    EXPECT_EQ(sim.pc(), 0u);

    ASSERT_FALSE(sim.step_cycle().has_value());
    EXPECT_EQ(sim.instructions_retired(), 1u);
    EXPECT_EQ(sim.registers().read(1), 1u);
    EXPECT_EQ(sim.pc(), 4u);
}

TEST(PipelineSimTest, IndependentInstructionsRetireOnePerCycleAfterFill) {
    Memory memory;
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory);

    ASSERT_FALSE(run_cycles(sim, 8).has_value());
    const std::optional<StopInfo> stop = sim.step_cycle();  // ebreak reaches WB in cycle 4 + 5
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(stop->pc, 16u);
    EXPECT_EQ(sim.counters().cycles, 9u);
    EXPECT_EQ(sim.instructions_retired(), 4u);
    EXPECT_EQ(sim.pc(), 16u);
    EXPECT_EQ(sim.registers().read(4), 4u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().flushes, 0u);
}

TEST(PipelineSimTest, RegisterFileWritesBeforeReadsInTheSameCycle) {
    Memory memory;
    load_program(memory, CONSUMER_THREE_BEHIND_PRODUCER);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 9);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(sim.registers().read(4), 10u);
    EXPECT_EQ(sim.counters().cycles, 9u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
}

// --- Memory ordering and commit point --------------------------------------------

TEST(PipelineSimTest, StoreCommitsBeforeAYoungerLoadReadsMemory) {
    Memory memory;
    load_program(memory, STORE_THEN_LOAD);
    memory.store32(0x100, 0xAAAAAAAAu);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 7).has_value());
    EXPECT_EQ(memory.load32(0x100), 0u);
    EXPECT_EQ(sim.registers().read(2), 0u);
}

TEST(PipelineSimTest, YoungerStoreBehindAStopNeverCommits) {
    Memory memory;
    load_program(memory, STORE_BEHIND_BREAKPOINT);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 6);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(memory.load32(0x100), 0u);
    EXPECT_EQ(sim.instructions_retired(), 1u);
}

// --- Stops -----------------------------------------------------------------------

TEST(PipelineSimTest, ExitSyscallReadsArchitecturalRegistersInWriteBack) {
    Memory memory;
    load_program(memory, EXIT_42);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 7);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Exit);
    EXPECT_EQ(stop->exit_code, 42u);
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(stop->raw_instruction, ECALL);
    EXPECT_EQ(sim.instructions_retired(), 2u);
    EXPECT_EQ(sim.pc(), 8u);
    EXPECT_EQ(sim.registers().read(A0), 42u);
}

TEST(PipelineSimTest, IllegalInstructionStopsWithoutRetiring) {
    Memory memory;
    load_program(memory, ILLEGAL_AFTER_ADD);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 6);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::IllegalInstruction);
    EXPECT_EQ(stop->pc, 4u);
    EXPECT_EQ(stop->raw_instruction, ALL_ONES);
    EXPECT_EQ(sim.instructions_retired(), 1u);
    EXPECT_EQ(sim.registers().read(1), 5u);
    EXPECT_EQ(sim.pc(), 4u);
}

TEST(PipelineSimTest, HaltedSimulatorDoesNotAdvance) {
    Memory memory;
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory);
    ASSERT_TRUE(run_cycles(sim, 9).has_value());

    const std::optional<StopInfo> again = sim.step_cycle();
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(again->reason, StopReason::Breakpoint);
    EXPECT_EQ(sim.run().reason, StopReason::Breakpoint);
    EXPECT_EQ(sim.run(0).reason, StopReason::Breakpoint);
    EXPECT_EQ(sim.counters().cycles, 9u);
    EXPECT_EQ(sim.instructions_retired(), 4u);
}

// --- Instruction limit and resuming ----------------------------------------------

TEST(PipelineSimTest, RunWithZeroLimitExecutesNoCycles) {
    Memory memory;
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory);

    const StopInfo stop = sim.run(0);
    EXPECT_EQ(stop.reason, StopReason::InstructionLimit);
    EXPECT_EQ(stop.pc, 0u);
    EXPECT_EQ(sim.counters().cycles, 0u);
}

TEST(PipelineSimTest, InstructionLimitAppliesPerRunCall) {
    Memory memory;
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory);

    const StopInfo first = sim.run(1);
    EXPECT_EQ(first.reason, StopReason::InstructionLimit);
    EXPECT_EQ(first.pc, 4u);
    EXPECT_EQ(sim.instructions_retired(), 1u);
    EXPECT_EQ(sim.counters().cycles, 5u);

    EXPECT_EQ(sim.run(2).reason, StopReason::InstructionLimit);
    EXPECT_EQ(sim.instructions_retired(), 3u);
    EXPECT_EQ(sim.counters().cycles, 7u);

    EXPECT_EQ(sim.run().reason, StopReason::Breakpoint);
    EXPECT_EQ(sim.counters().cycles, 9u);
}

TEST(PipelineSimTest, SplitRunsMatchAnUninterruptedRun) {
    for (const std::vector<uint64_t>& limits :
         {std::vector<uint64_t>{1, 1, 1, 1, 1}, {2, 1, 9}, {3, 100}}) {
        Memory whole_memory;
        load_program(whole_memory, INDEPENDENT_ADDS);
        PipelineSim whole(whole_memory);
        const StopInfo whole_stop = whole.run();

        Memory split_memory;
        load_program(split_memory, INDEPENDENT_ADDS);
        PipelineSim split(split_memory);
        StopInfo split_stop;
        for (const uint64_t limit : limits) {
            split_stop = split.run(limit);
        }

        EXPECT_EQ(split_stop.reason, whole_stop.reason);
        EXPECT_EQ(split_stop.pc, whole_stop.pc);
        expect_same_architectural_state(split, split_memory, whole, whole_memory);
    }
}

TEST(PipelineSimTest, SameRetirementBoundaryGivesIdenticalPipelineState) {
    Memory direct_memory;
    load_program(direct_memory, INDEPENDENT_ADDS);
    PipelineSim direct(direct_memory);
    ASSERT_EQ(direct.run(3).reason, StopReason::InstructionLimit);

    Memory split_memory;
    load_program(split_memory, INDEPENDENT_ADDS);
    PipelineSim split(split_memory);
    ASSERT_EQ(split.run(1).reason, StopReason::InstructionLimit);
    ASSERT_EQ(split.run(2).reason, StopReason::InstructionLimit);

    expect_same_architectural_state(split, split_memory, direct, direct_memory);
    expect_same_latches(split, direct);
}

// --- Register-dependency interlock (without forwarding) --------------------------
// Without forwarding, a consumer waits in ID until its producer is in WB (WB
// writes before ID reads): two stall cycles behind an adjacent producer.

TEST(PipelineSimTest, AdjacentDependencyStallsTwoCyclesWithoutForwarding) {
    Memory memory;
    load_program(memory, DEPENDENT_PAIR);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);

    const std::optional<StopInfo> stop = run_cycles(sim, 9);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(sim.registers().read(2), 10u);
    EXPECT_EQ(sim.counters().stall_cycles, 2u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u + 2u);
}

TEST(PipelineSimTest, DependencyOneInstructionApartStallsOneCycleWithoutForwarding) {
    Memory memory;
    load_program(memory, CONSUMER_TWO_BEHIND_PRODUCER);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);

    ASSERT_TRUE(run_cycles(sim, 9).has_value());
    EXPECT_EQ(sim.registers().read(2), 10u);
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u + 1u);
}

TEST(PipelineSimTest, StoreDataOperandWaitsForItsProducerWithoutForwarding) {
    Memory memory;
    load_program(memory, STORE_DATA_DEPENDENCY);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);

    ASSERT_TRUE(run_cycles(sim, 9).has_value());
    EXPECT_EQ(memory.load32(0x100), 7u);
    EXPECT_EQ(sim.counters().stall_cycles, 2u);
}

TEST(PipelineSimTest, BranchOperandWaitsForItsProducerWithoutForwarding) {
    Memory memory;
    load_program(memory, BRANCH_OPERAND_DEPENDENCY);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);

    const std::optional<StopInfo> stop = run_cycles(sim, 10);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->pc, 12u);
    EXPECT_EQ(sim.registers().read(2), 9u);
    EXPECT_EQ(sim.counters().stall_cycles, 2u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u + 2u);
}

TEST(PipelineSimTest, WritesToX0NeverCauseStalls) {
    Memory memory;
    load_program(memory, X0_NEVER_STALLS);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 7).has_value());
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u);
}

TEST(PipelineSimTest, LoadedValueIsAvailableAfterTheLoadWritesBackWithoutForwarding) {
    Memory memory;
    load_program(memory, LOAD_USE);
    memory.store32(0x100, 21);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);

    ASSERT_TRUE(run_cycles(sim, 9).has_value());
    EXPECT_EQ(sim.registers().read(2), 42u);
    EXPECT_EQ(sim.counters().stall_cycles, 2u);
}

// --- Control flow: redirect from EX ---------------------------------------------
// Each control instruction here runs once, so the BTB misses and fetch continues
// at pc + 4 with either predictor. A redirect (resolved next PC != predicted)
// squashes the two younger instructions (in ID and being fetched): two cycles.

TEST(PipelineSimTest, TakenBranchRedirectsAndCostsTwoCycles) {
    Memory memory;
    load_program(memory, TAKEN_BRANCH);
    PipelineSim sim(memory);
    const uint32_t initial_x2 = sim.registers().read(2);

    const std::optional<StopInfo> stop = run_cycles(sim, 9);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->pc, 12u);
    EXPECT_EQ(sim.registers().read(2), initial_x2);  // skipped
    EXPECT_EQ(sim.registers().read(3), 3u);
    EXPECT_EQ(sim.instructions_retired(), 2u);
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 9u);
}

TEST(PipelineSimTest, NotTakenBranchCostsNothing) {
    Memory memory;
    load_program(memory, NOT_TAKEN_BRANCH);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 7).has_value());
    EXPECT_EQ(sim.registers().read(2), 9u);
    EXPECT_EQ(sim.counters().flushes, 0u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u);
}

TEST(PipelineSimTest, TakenBranchToTheNextInstructionDoesNotFlush) {
    Memory memory;
    load_program(memory, TAKEN_BRANCH_TO_NEXT_INSTRUCTION);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 7).has_value());
    EXPECT_EQ(sim.registers().read(2), 9u);
    EXPECT_EQ(sim.counters().flushes, 0u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u);
}

TEST(PipelineSimTest, JalRedirectsAndWritesTheLinkRegister) {
    Memory memory;
    load_program(memory, JAL_SKIPS_ONE);
    PipelineSim sim(memory);
    const uint32_t initial_x2 = sim.registers().read(2);

    const std::optional<StopInfo> stop = run_cycles(sim, 8);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(sim.registers().read(1), 4u);
    EXPECT_EQ(sim.registers().read(2), initial_x2);  // skipped
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 8u);
}

TEST(PipelineSimTest, CallAndReturnThroughTheLinkRegister) {
    Memory memory;
    load_program(memory, CALL_AND_RETURN);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 13);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(sim.registers().read(1), 4u);
    EXPECT_EQ(sim.registers().read(A0), 42u);
    EXPECT_EQ(sim.instructions_retired(), 4u);
    EXPECT_EQ(sim.counters().flushes, 2u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 13u);
}

TEST(PipelineSimTest, IllegalInstructionOnTheWrongPathNeverStops) {
    Memory memory;
    load_program(memory, ILLEGAL_ON_WRONG_PATH);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 8);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(sim.instructions_retired(), 1u);
}

TEST(PipelineSimTest, RedirectSquashesAStalledYoungerInstructionWithoutForwarding) {
    Memory memory;
    load_program(memory, FLUSH_CANCELS_STALL);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);
    const uint32_t initial_x2 = sim.registers().read(2);

    ASSERT_TRUE(run_cycles(sim, 10).has_value());
    EXPECT_EQ(sim.registers().read(2), initial_x2);  // squashed while it would have stalled
    EXPECT_EQ(sim.registers().read(3), 3u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 10u);
}

TEST(PipelineSimTest, SplitRunsWithStallsAndFlushesMatchAnUninterruptedRunWithoutForwarding) {
    Memory whole_memory;
    load_program(whole_memory, COUNTDOWN_LOOP);
    PipelineSim whole(whole_memory, 0, WITHOUT_FORWARDING);
    const StopInfo whole_stop = whole.run();
    ASSERT_EQ(whole_stop.reason, StopReason::Breakpoint);
    ASSERT_EQ(whole.registers().read(2), 6u);
    ASSERT_GT(whole.counters().stall_cycles, 0u);
    ASSERT_GT(whole.counters().flushes, 0u);

    for (const std::vector<uint64_t>& limits :
         {std::vector<uint64_t>(12, 1), {4, 3, 100}, {10, 1, 1}}) {
        Memory split_memory;
        load_program(split_memory, COUNTDOWN_LOOP);
        PipelineSim split(split_memory, 0, WITHOUT_FORWARDING);
        StopInfo split_stop;
        for (const uint64_t limit : limits) {
            split_stop = split.run(limit);
        }
        EXPECT_EQ(split_stop.reason, whole_stop.reason);
        EXPECT_EQ(split_stop.pc, whole_stop.pc);
        expect_same_architectural_state(split, split_memory, whole, whole_memory);
    }

    Memory direct_memory;
    load_program(direct_memory, COUNTDOWN_LOOP);
    PipelineSim direct(direct_memory, 0, WITHOUT_FORWARDING);
    ASSERT_EQ(direct.run(7).reason, StopReason::InstructionLimit);
    Memory split_memory;
    load_program(split_memory, COUNTDOWN_LOOP);
    PipelineSim split(split_memory, 0, WITHOUT_FORWARDING);
    ASSERT_EQ(split.run(2).reason, StopReason::InstructionLimit);
    ASSERT_EQ(split.run(5).reason, StopReason::InstructionLimit);
    expect_same_architectural_state(split, split_memory, direct, direct_memory);
    expect_same_latches(split, direct);
}

// --- Faults ----------------------------------------------------------------------

TEST(PipelineSimTest, FetchFaultTravelsAsOneTokenWithItsPcAndStopsInWriteBack) {
    Memory memory(8);
    load_program(memory, FETCH_PAST_END);
    PipelineSim sim(memory);

    ASSERT_FALSE(run_cycles(sim, 3).has_value());
    EXPECT_TRUE(sim.state().if_id.valid);
    EXPECT_TRUE(sim.state().if_id.fetch_fault.has_value());
    EXPECT_EQ(sim.state().if_id.pc, 8u);
    EXPECT_TRUE(sim.state().fetch_suspended);
    EXPECT_EQ(sim.state().fetch_pc, 8u);

    ASSERT_FALSE(sim.step_cycle().has_value());
    EXPECT_TRUE(sim.state().id_ex.fetch_fault.has_value());
    EXPECT_EQ(sim.state().id_ex.instr.pc, 8u);
    EXPECT_FALSE(sim.state().if_id.valid);  // suspended: no second token

    ASSERT_FALSE(sim.step_cycle().has_value());
    EXPECT_TRUE(sim.state().ex_mem.fetch_fault.has_value());
    EXPECT_EQ(sim.state().ex_mem.instr.pc, 8u);
    EXPECT_FALSE(sim.state().id_ex.valid);
    EXPECT_FALSE(sim.state().if_id.valid);

    ASSERT_FALSE(sim.step_cycle().has_value());
    EXPECT_TRUE(sim.state().mem_wb.fetch_fault.has_value());
    EXPECT_EQ(sim.state().mem_wb.instr.pc, 8u);
    EXPECT_FALSE(sim.state().ex_mem.valid);

    const std::optional<StopInfo> stop = sim.step_cycle();
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::FetchFault);
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(stop->raw_instruction, 0u);
    ASSERT_TRUE(stop->memory_fault.has_value());
    EXPECT_EQ(stop->memory_fault->address(), 8u);
    EXPECT_EQ(stop->memory_fault->size(), 4u);
    EXPECT_EQ(stop->memory_fault->reason(), rv::mem::FaultReason::OutOfBounds);
    EXPECT_EQ(sim.counters().cycles, 7u);
    EXPECT_EQ(sim.instructions_retired(), 2u);
    EXPECT_EQ(sim.pc(), 8u);
}

TEST(PipelineSimTest, RedirectSquashesAWrongPathFetchFaultAndResumesFetching) {
    Memory memory(16);
    load_program(memory, FETCH_FAULT_ON_WRONG_PATH);
    PipelineSim sim(memory);

    ASSERT_FALSE(run_cycles(sim, 5).has_value());
    EXPECT_TRUE(sim.state().if_id.fetch_fault.has_value());
    EXPECT_EQ(sim.state().if_id.pc, 16u);
    EXPECT_TRUE(sim.state().fetch_suspended);

    ASSERT_FALSE(sim.step_cycle().has_value());  // the jal at 12 redirects to 4
    EXPECT_FALSE(sim.state().fetch_suspended);
    EXPECT_FALSE(sim.state().if_id.valid);
    EXPECT_FALSE(sim.state().id_ex.valid);
    EXPECT_EQ(sim.state().fetch_pc, 4u);

    const std::optional<StopInfo> stop = run_cycles(sim, 5);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(stop->pc, 4u);
    EXPECT_EQ(sim.instructions_retired(), 2u);
    EXPECT_EQ(sim.counters().flushes, 2u);
    EXPECT_EQ(sim.counters().cycles, 11u);
}

TEST(PipelineSimTest, LoadFaultStopsInWriteBackWithoutForwarding) {
    Memory memory;
    load_program(memory, LOAD_FAULT);
    PipelineSim sim(memory, 0, WITHOUT_FORWARDING);

    const std::optional<StopInfo> stop = run_cycles(sim, 8);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::MemoryFault);
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(stop->raw_instruction, LW_X6_0_X5);
    ASSERT_TRUE(stop->memory_fault.has_value());
    EXPECT_EQ(stop->memory_fault->address(), 0xFFFFFFFCu);
    EXPECT_EQ(stop->memory_fault->access(), rv::mem::AccessType::Load);
    EXPECT_EQ(stop->memory_fault->reason(), rv::mem::FaultReason::OutOfBounds);
    EXPECT_EQ(sim.registers().read(6), 123u);
    EXPECT_EQ(sim.instructions_retired(), 2u);
    EXPECT_EQ(sim.pc(), 8u);
    EXPECT_EQ(sim.counters().cycles, 8u);
}

TEST(PipelineSimTest, StoreFaultStopsInWriteBackAndLeavesMemoryUnchanged) {
    Memory memory;
    load_program(memory, STORE_FAULT);
    const std::vector<uint8_t> memory_before = memory.bytes();
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 9);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::MemoryFault);
    EXPECT_EQ(stop->pc, 8u);
    EXPECT_EQ(stop->raw_instruction, SW_X1_0_X5);
    ASSERT_TRUE(stop->memory_fault.has_value());
    EXPECT_EQ(stop->memory_fault->address(), 0x101u);
    EXPECT_EQ(stop->memory_fault->access(), rv::mem::AccessType::Store);
    EXPECT_EQ(stop->memory_fault->reason(), rv::mem::FaultReason::Misaligned);
    EXPECT_TRUE(memory.bytes() == memory_before);
    EXPECT_EQ(sim.instructions_retired(), 2u);
}

TEST(PipelineSimTest, MisalignedJumpTargetStopsWithoutLinkWrite) {
    Memory memory;
    load_program(memory, MISALIGNED_JUMP_TARGET);
    PipelineSim sim(memory);
    const uint32_t initial_x1 = sim.registers().read(1);

    const std::optional<StopInfo> stop = run_cycles(sim, 10);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::MisalignedTarget);
    EXPECT_EQ(stop->pc, 4u);
    EXPECT_EQ(stop->trap_value, 0x102u);
    EXPECT_EQ(sim.registers().read(1), initial_x1);
    EXPECT_EQ(sim.instructions_retired(), 1u);
}

TEST(PipelineSimTest, InFlightStoreDoesNotCommitAtTheLimitAndCommitsOnResume) {
    Memory memory;
    load_program(memory, STORE_IN_FLIGHT_AT_LIMIT);
    PipelineSim sim(memory);
    const uint32_t stored_value = sim.registers().read(SP);

    Memory oracle_memory;
    load_program(oracle_memory, STORE_IN_FLIGHT_AT_LIMIT);
    FunctionalSim oracle(oracle_memory);

    ASSERT_EQ(sim.run(1).reason, StopReason::InstructionLimit);
    ASSERT_EQ(oracle.run(1).reason, StopReason::InstructionLimit);
    EXPECT_EQ(sim.counters().cycles, 5u);
    ASSERT_TRUE(sim.state().mem_wb.valid);
    EXPECT_EQ(sim.state().mem_wb.instr.raw, SW_X2_256_X0);
    EXPECT_EQ(memory.load32(0x100), 0u);
    EXPECT_TRUE(memory.bytes() == oracle_memory.bytes());

    const StopInfo stop = sim.run();
    ASSERT_EQ(oracle.run().reason, StopReason::Breakpoint);
    EXPECT_EQ(stop.reason, StopReason::Breakpoint);
    EXPECT_EQ(memory.load32(0x100), stored_value);
    EXPECT_EQ(sim.instructions_retired(), 2u);
    EXPECT_TRUE(memory.bytes() == oracle_memory.bytes());
}

// --- Forwarding (default configuration) -------------------------------------------
// EX/MEM->EX forwards from the instruction one ahead, MEM/WB->EX from two ahead.
// Only a load directly ahead of its consumer still stalls, for one cycle.

TEST(PipelineSimTest, ForwardingIsEnabledByDefault) {
    Memory memory;
    EXPECT_TRUE(PipelineSim(memory).config().forwarding);
}

TEST(PipelineSimTest, AdjacentDependencyIsForwardedFromExMem) {
    Memory memory;
    load_program(memory, DEPENDENT_PAIR);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 7).has_value());
    EXPECT_EQ(sim.registers().read(2), 10u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u);
}

TEST(PipelineSimTest, DependencyOneInstructionApartIsForwardedFromMemWb) {
    Memory memory;
    load_program(memory, CONSUMER_TWO_BEHIND_PRODUCER);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(sim.registers().read(2), 10u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u);
}

TEST(PipelineSimTest, ConsecutiveWritesForwardTheYoungestValue) {
    // In the add's EX cycle both EX/MEM (x1 = 2) and MEM/WB (x1 = 1) write x1.
    Memory memory;
    load_program(memory, CONSECUTIVE_WRITES_TO_ONE_REGISTER);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(sim.registers().read(4), 4u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u);
}

TEST(PipelineSimTest, TwoOperandsForwardFromDifferentSources) {
    // rs1 (x1) from MEM/WB and rs2 (x3) from EX/MEM in the same cycle.
    Memory memory;
    load_program(memory, OPERANDS_FROM_TWO_SOURCES);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(sim.registers().read(4), 12u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u);
}

TEST(PipelineSimTest, StoreDataIsForwarded) {
    Memory memory;
    load_program(memory, STORE_DATA_DEPENDENCY);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 7).has_value());
    EXPECT_EQ(memory.load32(0x100), 7u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u);
}

TEST(PipelineSimTest, BranchOperandIsForwarded) {
    Memory memory;
    load_program(memory, BRANCH_OPERAND_DEPENDENCY);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 8);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->pc, 12u);
    EXPECT_EQ(sim.registers().read(2), 9u);  // not taken: x1 == 1 was forwarded
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u);
}

TEST(PipelineSimTest, JalrBaseIsForwarded) {
    // The jalr redirects in its EX cycle (4); the target is fetched in cycle 5.
    Memory memory;
    load_program(memory, JALR_BASE_FROM_PREVIOUS_INSTRUCTION);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 9);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->pc, 12u);
    EXPECT_EQ(sim.registers().read(4), 0u);  // skipped
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 9u);
}

TEST(PipelineSimTest, LoadUseStallsOneCycle) {
    Memory memory;
    load_program(memory, LOAD_USE);
    memory.store32(0x100, 21);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(sim.registers().read(2), 42u);
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u + 1u);
}

TEST(PipelineSimTest, LoadToStoreDataStallsOneCycle) {
    Memory memory;
    load_program(memory, LOAD_THEN_STORE_OF_LOADED_VALUE);
    memory.store32(0x100, 0x1234);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(memory.load32(0x104), 0x1234u);
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u + 1u);
}

TEST(PipelineSimTest, LoadToStoreAddressStallsOneCycle) {
    // A stale x1 (0) would store over the program at address 0.
    Memory memory;
    load_program(memory, LOAD_THEN_STORE_TO_LOADED_ADDRESS);
    memory.store32(0x100, 0x200);
    PipelineSim sim(memory);
    const uint32_t stored_value = sim.registers().read(SP);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(memory.load32(0x200), stored_value);
    EXPECT_EQ(memory.load32(0), LW_X1_256_X0);
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().cycles, 2u + 5u + 1u);
}

TEST(PipelineSimTest, LoadToBranchStallsOneCycle) {
    // x1 = 7 makes the branch not taken; a stale x1 = 0 would take it.
    Memory memory;
    load_program(memory, LOAD_THEN_BRANCH);
    memory.store32(0x100, 7);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 9).has_value());
    EXPECT_EQ(sim.registers().read(4), 9u);
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().flushes, 0u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u + 1u);
}

TEST(PipelineSimTest, LoadToJalrStallsOneCycle) {
    // One stall, then the jalr redirects in cycle 5; the target is fetched in 6.
    Memory memory;
    load_program(memory, LOAD_THEN_JALR);
    memory.store32(0x100, 12);
    PipelineSim sim(memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 10);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->pc, 12u);
    EXPECT_EQ(sim.registers().read(4), 0u);  // skipped
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 10u);
}

TEST(PipelineSimTest, StallBehindAStoppingInstructionIsCountedButCostsNoCycle) {
    // stall_cycles counts cycles in which ID held an instruction, including one
    // that never retires; the run still stops when a lone ebreak would.
    Memory memory;
    load_program(memory, STALL_BEHIND_STOPPING_INSTRUCTION);
    PipelineSim sim(memory);

    Memory lone_memory;
    load_program(lone_memory, {EBREAK});
    PipelineSim lone(lone_memory);

    const std::optional<StopInfo> stop = run_cycles(sim, 5);
    ASSERT_TRUE(stop.has_value());
    ASSERT_TRUE(run_cycles(lone, 5).has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(stop->pc, 0u);
    EXPECT_EQ(sim.instructions_retired(), 0u);
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(lone.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, lone.counters().cycles);
    EXPECT_EQ(sim.counters().cycles, 5u);
}

TEST(PipelineSimTest, LoadTwoAheadIsForwardedWithoutStalling) {
    Memory memory;
    load_program(memory, LOAD_TWO_AHEAD_OF_USE);
    memory.store32(0x100, 21);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 8).has_value());
    EXPECT_EQ(sim.registers().read(4), 42u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u);
}

TEST(PipelineSimTest, YoungerLoadSuppliesTheRegisterOverAnOlderAluWrite) {
    Memory memory;
    load_program(memory, ALU_THEN_LOAD_TO_SAME_REGISTER);
    memory.store32(0x100, 21);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 9).has_value());
    EXPECT_EQ(sim.registers().read(4), 42u);  // 2 * 21, not 2 * 5
    EXPECT_EQ(sim.counters().stall_cycles, 1u);
    EXPECT_EQ(sim.counters().cycles, 3u + 5u + 1u);
}

TEST(PipelineSimTest, FaultsAreNotDelayedByDependencyStallsWithForwarding) {
    Memory load_memory;
    load_program(load_memory, LOAD_FAULT);
    PipelineSim load_sim(load_memory);
    const std::optional<StopInfo> load_stop = run_cycles(load_sim, 7);
    ASSERT_TRUE(load_stop.has_value());
    EXPECT_EQ(load_stop->reason, StopReason::MemoryFault);
    EXPECT_EQ(load_stop->pc, 8u);
    EXPECT_EQ(load_sim.counters().stall_cycles, 0u);
    EXPECT_EQ(load_sim.counters().cycles, 7u);

    Memory store_memory;
    load_program(store_memory, STORE_FAULT);
    PipelineSim store_sim(store_memory);
    const std::optional<StopInfo> store_stop = run_cycles(store_sim, 7);
    ASSERT_TRUE(store_stop.has_value());
    EXPECT_EQ(store_stop->reason, StopReason::MemoryFault);
    EXPECT_EQ(store_stop->pc, 8u);
    EXPECT_EQ(store_sim.counters().stall_cycles, 0u);
    EXPECT_EQ(store_sim.counters().cycles, 7u);
}

TEST(PipelineSimTest, RedirectSquashesAWrongPathConsumerWithForwarding) {
    // A stall and a redirect cannot coincide with forwarding (a load-use stall
    // needs a load in EX); the squashed add must still have no effect.
    Memory memory;
    load_program(memory, FLUSH_CANCELS_STALL);
    PipelineSim sim(memory);
    const uint32_t initial_x2 = sim.registers().read(2);

    ASSERT_TRUE(run_cycles(sim, 10).has_value());
    EXPECT_EQ(sim.registers().read(2), initial_x2);
    EXPECT_EQ(sim.registers().read(3), 3u);
    EXPECT_EQ(sim.counters().stall_cycles, 0u);
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 10u);
}

TEST(PipelineSimTest, SplitRunsWithLoadUseStallsAndFlushesMatchInBothConfigurations) {
    for (const PipelineConfig config : {PipelineConfig{true}, PipelineConfig{false}}) {
        SCOPED_TRACE(config.forwarding ? "with forwarding" : "without forwarding");
        Memory whole_memory;
        load_program(whole_memory, LOAD_USE_LOOP);
        whole_memory.store32(0x100, 5);
        PipelineSim whole(whole_memory, 0, config);
        const StopInfo whole_stop = whole.run();
        ASSERT_EQ(whole_stop.reason, StopReason::Breakpoint);
        ASSERT_EQ(whole.registers().read(4), 15u);
        ASSERT_GT(whole.counters().stall_cycles, 0u);
        ASSERT_GT(whole.counters().flushes, 0u);

        for (const std::vector<uint64_t>& limits :
             {std::vector<uint64_t>(14, 1), {3, 5, 100}, {12, 1, 1}}) {
            Memory split_memory;
            load_program(split_memory, LOAD_USE_LOOP);
            split_memory.store32(0x100, 5);
            PipelineSim split(split_memory, 0, config);
            StopInfo split_stop;
            for (const uint64_t limit : limits) {
                split_stop = split.run(limit);
            }
            EXPECT_EQ(split_stop.reason, whole_stop.reason);
            EXPECT_EQ(split_stop.pc, whole_stop.pc);
            expect_same_architectural_state(split, split_memory, whole, whole_memory);
        }

        Memory direct_memory;
        load_program(direct_memory, LOAD_USE_LOOP);
        direct_memory.store32(0x100, 5);
        PipelineSim direct(direct_memory, 0, config);
        ASSERT_EQ(direct.run(6).reason, StopReason::InstructionLimit);
        Memory split_memory;
        load_program(split_memory, LOAD_USE_LOOP);
        split_memory.store32(0x100, 5);
        PipelineSim split(split_memory, 0, config);
        ASSERT_EQ(split.run(2).reason, StopReason::InstructionLimit);
        ASSERT_EQ(split.run(4).reason, StopReason::InstructionLimit);
        expect_same_architectural_state(split, split_memory, direct, direct_memory);
        expect_same_latches(split, direct);
    }
}

// --- Branch prediction ------------------------------------------------------------

namespace {
    std::unique_ptr<rv::predict::BranchPredictor> not_taken() {
        return std::make_unique<rv::predict::NotTakenPredictor>();
    }

    // Predicts given next PCs for given PCs (pc + 4 otherwise); learns nothing.
    class ScriptedPredictor final : public rv::predict::BranchPredictor {
    public:
        ScriptedPredictor(const uint32_t pc, const uint32_t next_pc)
            : pc_(pc), next_pc_(next_pc) {}
        uint32_t predict_next_pc(const uint32_t pc) const override {
            return pc == pc_ ? next_pc_ : pc + 4;
        }
        void update(const rv::predict::ResolvedControl&) override {}
        std::string name() const override { return "scripted"; }

    private:
        uint32_t pc_;
        uint32_t next_pc_;
    };

    // Not-taken predictions; records every update.
    class RecordingPredictor final : public rv::predict::BranchPredictor {
    public:
        explicit RecordingPredictor(std::vector<rv::predict::ResolvedControl>& log) : log_(log) {}
        uint32_t predict_next_pc(const uint32_t pc) const override { return pc + 4; }
        void update(const rv::predict::ResolvedControl& resolved) override {
            log_.push_back(resolved);
        }
        std::string name() const override { return "recording"; }

    private:
        std::vector<rv::predict::ResolvedControl>& log_;
    };

    std::vector<rv::predict::ResolvedControl> updates_for(const std::vector<uint32_t>& program,
                                                          const uint64_t max_cycles) {
        std::vector<rv::predict::ResolvedControl> log;
        Memory memory;
        load_program(memory, program);
        PipelineSim sim(memory, 0, PipelineConfig{},
                        std::make_unique<RecordingPredictor>(log));
        EXPECT_TRUE(run_cycles(sim, max_cycles).has_value());
        return log;
    }
}

TEST(PipelineSimTest, RejectsANullPredictor) {
    Memory memory;
    EXPECT_THROW(PipelineSim(memory, 0, PipelineConfig{}, nullptr), std::invalid_argument);
}

TEST(PipelineSimTest, BhtPredictorIsTheDefault) {
    Memory memory;
    EXPECT_EQ(PipelineSim(memory).predictor().name(), "bht");
}

TEST(PipelineSimTest, NotTakenPredictorRedirectsOnEveryTakenLoopBranch) {
    // 17 retired + 4 fill + 1 stopping ebreak + 2 x 4 redirects (four taken bne).
    Memory memory;
    load_program(memory, COUNTDOWN_FROM_FIVE);
    PipelineSim sim(memory, 0, PipelineConfig{}, not_taken());

    ASSERT_TRUE(run_cycles(sim, 30).has_value());
    EXPECT_EQ(sim.registers().read(2), 15u);
    EXPECT_EQ(sim.counters().flushes, 4u);
    EXPECT_EQ(sim.counters().cycles, 30u);
}

TEST(PipelineSimTest, BhtPredictsTheLoopBranchAfterItsFirstExecution) {
    // Redirects only on the first bne (BTB miss) and the loop exit (predicted taken).
    Memory memory;
    load_program(memory, COUNTDOWN_FROM_FIVE);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 26).has_value());
    EXPECT_EQ(sim.registers().read(2), 15u);
    EXPECT_EQ(sim.counters().flushes, 2u);
    EXPECT_EQ(sim.counters().cycles, 26u);
}

TEST(PipelineSimTest, BhtPredictsAJumpAfterItsFirstExecution) {
    // Redirects: the first jal, the first bne and the loop exit; 10 retired.
    Memory memory;
    load_program(memory, JUMP_IN_LOOP);
    PipelineSim sim(memory);

    ASSERT_TRUE(run_cycles(sim, 21).has_value());
    EXPECT_EQ(sim.registers().read(1), 0u);
    EXPECT_EQ(sim.registers().read(4), 0u);  // always skipped
    EXPECT_EQ(sim.instructions_retired(), 10u);
    EXPECT_EQ(sim.counters().flushes, 3u);
    EXPECT_EQ(sim.counters().cycles, 21u);
}

TEST(PipelineSimTest, MispredictionIntoAFetchFaultIsSquashedAndFetchResumes) {
    // The addi at 0 is predicted to jump to 0x1000 (outside memory): the fetch
    // there faults on the wrong path; the redirect in cycle 3 squashes it.
    Memory memory(64);
    load_program(memory, INDEPENDENT_ADDS);
    PipelineSim sim(memory, 0, PipelineConfig{}, std::make_unique<ScriptedPredictor>(0, 0x1000));

    ASSERT_FALSE(run_cycles(sim, 2).has_value());
    EXPECT_TRUE(sim.state().if_id.fetch_fault.has_value());
    EXPECT_EQ(sim.state().if_id.pc, 0x1000u);
    EXPECT_TRUE(sim.state().fetch_suspended);

    ASSERT_FALSE(sim.step_cycle().has_value());
    EXPECT_FALSE(sim.state().fetch_suspended);
    EXPECT_FALSE(sim.state().if_id.valid);
    EXPECT_EQ(sim.state().fetch_pc, 4u);

    const std::optional<StopInfo> stop = run_cycles(sim, 8);
    ASSERT_TRUE(stop.has_value());
    EXPECT_EQ(stop->reason, StopReason::Breakpoint);
    EXPECT_EQ(stop->pc, 16u);
    EXPECT_EQ(sim.instructions_retired(), 4u);
    EXPECT_EQ(sim.counters().flushes, 1u);
    EXPECT_EQ(sim.counters().cycles, 11u);
}

TEST(PipelineSimTest, ResolvedControlInstructionsUpdateThePredictor) {
    const auto taken = updates_for(TAKEN_BRANCH, 9);
    ASSERT_EQ(taken.size(), 1u);
    EXPECT_EQ(taken[0].pc, 0u);
    EXPECT_EQ(taken[0].kind, rv::predict::ControlKind::ConditionalBranch);
    EXPECT_TRUE(taken[0].taken);
    EXPECT_EQ(taken[0].target, 8u);

    const auto not_taken_branch = updates_for(NOT_TAKEN_BRANCH, 7);
    ASSERT_EQ(not_taken_branch.size(), 1u);
    EXPECT_FALSE(not_taken_branch[0].taken);

    const auto jal = updates_for(JAL_SKIPS_ONE, 8);
    ASSERT_EQ(jal.size(), 1u);
    EXPECT_EQ(jal[0].kind, rv::predict::ControlKind::Jal);
    EXPECT_EQ(jal[0].target, 8u);

    EXPECT_TRUE(updates_for(INDEPENDENT_ADDS, 9).empty());
}

TEST(PipelineSimTest, TrappingControlInstructionsDoNotUpdateThePredictor) {
    EXPECT_TRUE(updates_for(MISALIGNED_JUMP_TARGET, 10).empty());
}

TEST(PipelineSimTest, SplitRunsWithTheBhtPredictorMatchAnUninterruptedRun) {
    Memory whole_memory;
    load_program(whole_memory, JUMP_IN_LOOP);
    PipelineSim whole(whole_memory);
    const StopInfo whole_stop = whole.run();
    ASSERT_EQ(whole_stop.reason, StopReason::Breakpoint);
    ASSERT_EQ(whole.counters().cycles, 21u);

    for (const std::vector<uint64_t>& limits :
         {std::vector<uint64_t>(11, 1), {4, 3, 100}, {9, 1, 1}}) {
        Memory split_memory;
        load_program(split_memory, JUMP_IN_LOOP);
        PipelineSim split(split_memory);
        StopInfo split_stop;
        for (const uint64_t limit : limits) {
            split_stop = split.run(limit);
        }
        EXPECT_EQ(split_stop.reason, whole_stop.reason);
        EXPECT_EQ(split_stop.pc, whole_stop.pc);
        expect_same_architectural_state(split, split_memory, whole, whole_memory);
    }

    Memory direct_memory;
    load_program(direct_memory, JUMP_IN_LOOP);
    PipelineSim direct(direct_memory);
    ASSERT_EQ(direct.run(6).reason, StopReason::InstructionLimit);
    Memory split_memory;
    load_program(split_memory, JUMP_IN_LOOP);
    PipelineSim split(split_memory);
    ASSERT_EQ(split.run(2).reason, StopReason::InstructionLimit);
    ASSERT_EQ(split.run(4).reason, StopReason::InstructionLimit);
    expect_same_architectural_state(split, split_memory, direct, direct_memory);
    expect_same_latches(split, direct);
}

// --- Prediction statistics (retired instructions, counted in WB) ------------------

TEST(PipelineSimTest, CountsRetiredBranchesAndMispredictionsForEachPredictor) {
    Memory bht_memory;
    load_program(bht_memory, COUNTDOWN_FROM_FIVE);
    PipelineSim bht(bht_memory);
    ASSERT_TRUE(run_cycles(bht, 26).has_value());
    EXPECT_EQ(bht.counters().branches, 5u);
    EXPECT_EQ(bht.counters().branch_mispredictions, 2u);  // first execution and loop exit
    EXPECT_EQ(bht.counters().jumps, 0u);

    Memory baseline_memory;
    load_program(baseline_memory, COUNTDOWN_FROM_FIVE);
    PipelineSim baseline(baseline_memory, 0, PipelineConfig{}, not_taken());
    ASSERT_TRUE(run_cycles(baseline, 30).has_value());
    EXPECT_EQ(baseline.counters().branches, 5u);
    EXPECT_EQ(baseline.counters().branch_mispredictions, 4u);  // every taken bne
}

TEST(PipelineSimTest, CountsRetiredJumpsAndMispredictionsSeparately) {
    Memory bht_memory;
    load_program(bht_memory, JUMP_IN_LOOP);
    PipelineSim bht(bht_memory);
    ASSERT_TRUE(run_cycles(bht, 21).has_value());
    EXPECT_EQ(bht.counters().jumps, 3u);
    EXPECT_EQ(bht.counters().jump_mispredictions, 1u);  // first execution only
    EXPECT_EQ(bht.counters().branches, 3u);
    EXPECT_EQ(bht.counters().branch_mispredictions, 2u);

    Memory baseline_memory;
    load_program(baseline_memory, JUMP_IN_LOOP);
    PipelineSim baseline(baseline_memory, 0, PipelineConfig{}, not_taken());
    ASSERT_TRUE(run_cycles(baseline, 30).has_value());
    EXPECT_EQ(baseline.counters().jumps, 3u);
    EXPECT_EQ(baseline.counters().jump_mispredictions, 3u);
    EXPECT_EQ(baseline.counters().branch_mispredictions, 2u);
}

TEST(PipelineSimTest, PredictionStatisticsCountOnlyRetiredControlInstructions) {
    // A redirect behind a stopping instruction is a flush but not a retired
    // misprediction.
    Memory behind_stop_memory;
    load_program(behind_stop_memory, BRANCH_BEHIND_STOP);
    PipelineSim behind_stop(behind_stop_memory);
    ASSERT_TRUE(run_cycles(behind_stop, 5).has_value());
    EXPECT_EQ(behind_stop.counters().flushes, 1u);
    EXPECT_EQ(behind_stop.counters().branches, 0u);
    EXPECT_EQ(behind_stop.counters().branch_mispredictions, 0u);

    // A trapping jump does not retire.
    Memory trap_memory;
    load_program(trap_memory, MISALIGNED_JUMP_TARGET);
    PipelineSim trap(trap_memory);
    ASSERT_TRUE(run_cycles(trap, 10).has_value());
    EXPECT_EQ(trap.counters().jumps, 0u);

    // A mispredicted non-control instruction is a flush but neither a branch nor a jump.
    Memory scripted_memory(64);
    load_program(scripted_memory, INDEPENDENT_ADDS);
    PipelineSim scripted(scripted_memory, 0, PipelineConfig{},
                         std::make_unique<ScriptedPredictor>(0, 0x1000));
    ASSERT_TRUE(run_cycles(scripted, 11).has_value());
    EXPECT_EQ(scripted.counters().flushes, 1u);
    EXPECT_EQ(scripted.counters().branches + scripted.counters().jumps, 0u);
}
