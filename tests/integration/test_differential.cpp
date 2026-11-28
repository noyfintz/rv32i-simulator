#include <gtest/gtest.h>
#include "rv/io/loader.hpp"
#include "rv/sim/functional_sim.hpp"
#include "rv/sim/pipeline_sim.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../support/test_programs.hpp"
#include "rv/predict/branch_predictor.hpp"

// Differential test: the pipeline must leave the same architectural state as
// the functional simulator (the oracle) after every retired instruction and at
// the stop, including the stop details.
using namespace rv::sim;
using rv::mem::Memory;

namespace {
    // Full memory is compared at this retirement interval and at the stop;
    // comparing 1 MiB after every instruction would dominate the run time.
    constexpr uint64_t MEMORY_COMPARE_INTERVAL = 1000;

    void expect_same_stop(const StopInfo& pipeline, const StopInfo& oracle) {
        EXPECT_EQ(pipeline.reason, oracle.reason);
        EXPECT_EQ(pipeline.pc, oracle.pc);
        EXPECT_EQ(pipeline.raw_instruction, oracle.raw_instruction);
        EXPECT_EQ(pipeline.exit_code, oracle.exit_code);
        EXPECT_EQ(pipeline.trap_value, oracle.trap_value);
        ASSERT_EQ(pipeline.memory_fault.has_value(), oracle.memory_fault.has_value());
        if (oracle.memory_fault) {
            EXPECT_EQ(pipeline.memory_fault->address(), oracle.memory_fault->address());
            EXPECT_EQ(pipeline.memory_fault->size(), oracle.memory_fault->size());
            EXPECT_EQ(pipeline.memory_fault->access(), oracle.memory_fault->access());
            EXPECT_EQ(pipeline.memory_fault->reason(), oracle.memory_fault->reason());
        }
    }

    // Advances the pipeline one cycle at a time and the oracle once per
    // pipeline retirement. A stopping instruction does not retire, so at the
    // pipeline's stop the oracle steps once more to reach its own stop.
    // Bounded: a deadlocked pipeline fails instead of hanging.
    // One pipeline configuration: forwarding on or off, and a predictor name.
    struct Setup {
        bool forwarding;
        const char* predictor;
    };

    void expect_identical_execution(const Memory& initial_memory, const Setup setup,
                                    const uint32_t entry_pc = 0) {
        Memory oracle_memory = initial_memory;
        Memory pipeline_memory = initial_memory;
        FunctionalSim oracle(oracle_memory, entry_pc);
        PipelineConfig config;
        config.forwarding = setup.forwarding;
        PipelineSim pipeline(pipeline_memory, entry_pc, config,
                             rv::predict::make_predictor(setup.predictor));

        while (true) {
            ASSERT_LE(pipeline.counters().cycles, 10 * pipeline.instructions_retired() + 100)
                << "pipeline is not making progress";
            const uint64_t retired_before = pipeline.instructions_retired();
            const std::optional<StopInfo> pipeline_stop = pipeline.step_cycle();

            if (pipeline.instructions_retired() != retired_before) {
                ASSERT_FALSE(oracle.step().has_value())
                    << "oracle stopped where the pipeline retired, pc " << oracle.pc();
                ASSERT_EQ(pipeline.registers().values(), oracle.registers().values())
                    << "after " << pipeline.instructions_retired() << " instructions";
                ASSERT_EQ(pipeline.pc(), oracle.pc());
                ASSERT_EQ(pipeline.instructions_retired(), oracle.instructions_retired());
                if (pipeline.instructions_retired() % MEMORY_COMPARE_INTERVAL == 0) {
                    ASSERT_TRUE(pipeline_memory.bytes() == oracle_memory.bytes())
                        << "after " << pipeline.instructions_retired() << " instructions";
                }
            }

            if (pipeline_stop) {
                const std::optional<StopInfo> oracle_stop = oracle.step();
                ASSERT_TRUE(oracle_stop.has_value()) << describe(*pipeline_stop);
                expect_same_stop(*pipeline_stop, *oracle_stop);
                EXPECT_EQ(pipeline.registers().values(), oracle.registers().values());
                EXPECT_TRUE(pipeline_memory.bytes() == oracle_memory.bytes());
                EXPECT_EQ(pipeline.pc(), oracle.pc());
                EXPECT_EQ(pipeline.instructions_retired(), oracle.instructions_retired());
                return;
            }
        }
    }

    Memory memory_with_program(const std::vector<uint32_t>& program,
                               const std::size_t memory_size = Memory::DEFAULT_SIZE) {
        Memory memory(memory_size);
        uint32_t address = 0;
        for (const uint32_t word : program) {
            memory.store32(address, word);
            address += 4;
        }
        return memory;
    }

    Memory memory_with_benchmark(const std::string& name) {
        Memory memory;
        rv::io::load_flat_binary(memory, std::string(RV_BENCHMARK_DIR) + "/" + name + ".bin");
        return memory;
    }
}

// Every case runs on the pipeline in all four configurations: forwarding on or
// off, with the BHT or the not-taken predictor.
class DifferentialTest : public ::testing::TestWithParam<Setup> {};

INSTANTIATE_TEST_SUITE_P(
    Pipeline, DifferentialTest,
    ::testing::Values(Setup{true, "bht"}, Setup{true, "not-taken"}, Setup{false, "bht"},
                      Setup{false, "not-taken"}),
    [](const ::testing::TestParamInfo<Setup>& info) {
        return std::string(info.param.forwarding ? "Forwarding" : "NoForwarding") +
               (std::string(info.param.predictor) == "bht" ? "Bht" : "NotTaken");
    });

// --- Benchmark programs ----------------------------------------------------------

TEST_P(DifferentialTest, SumLoop) {
    expect_identical_execution(memory_with_benchmark("sum_loop"), GetParam());
}

TEST_P(DifferentialTest, RecursiveFibonacci) {
    expect_identical_execution(memory_with_benchmark("fibonacci"), GetParam());
}

TEST_P(DifferentialTest, BubbleSort) {
    expect_identical_execution(memory_with_benchmark("bubble_sort"), GetParam());
}

// --- Focused hazard and stop programs --------------------------------------------

TEST_P(DifferentialTest, HazardPrograms) {
    using namespace rv::test::programs;
    for (const std::vector<uint32_t>* program :
         {&INDEPENDENT_ADDS, &CONSUMER_THREE_BEHIND_PRODUCER, &DEPENDENT_PAIR,
          &CONSUMER_TWO_BEHIND_PRODUCER, &STORE_DATA_DEPENDENCY, &BRANCH_OPERAND_DEPENDENCY,
          &X0_NEVER_STALLS, &TAKEN_BRANCH, &NOT_TAKEN_BRANCH, &TAKEN_BRANCH_TO_NEXT_INSTRUCTION,
          &JAL_SKIPS_ONE, &CALL_AND_RETURN, &FLUSH_CANCELS_STALL, &COUNTDOWN_LOOP,
          &CONSECUTIVE_WRITES_TO_ONE_REGISTER, &OPERANDS_FROM_TWO_SOURCES,
          &JALR_BASE_FROM_PREVIOUS_INSTRUCTION, &COUNTDOWN_FROM_FIVE, &JUMP_IN_LOOP}) {
        SCOPED_TRACE(::testing::Message() << "program starting with 0x" << std::hex
                                          << program->front());
        expect_identical_execution(memory_with_program(*program), GetParam());
    }
}

// Programs that load from 0x100, with a value chosen so a stale operand would
// change the result.
TEST_P(DifferentialTest, MemoryOrderingAndLoadPrograms) {
    using namespace rv::test::programs;
    Memory store_then_load = memory_with_program(STORE_THEN_LOAD);
    store_then_load.store32(0x100, 0xAAAAAAAAu);
    expect_identical_execution(store_then_load, GetParam());

    for (const auto& [program, loaded_value] :
         {std::pair{&LOAD_USE, 21u}, std::pair{&LOAD_THEN_STORE_OF_LOADED_VALUE, 0x1234u},
          std::pair{&LOAD_THEN_BRANCH, 7u}, std::pair{&LOAD_THEN_JALR, 12u},
          std::pair{&LOAD_TWO_AHEAD_OF_USE, 21u}, std::pair{&ALU_THEN_LOAD_TO_SAME_REGISTER, 21u},
          std::pair{&LOAD_USE_LOOP, 5u}}) {
        SCOPED_TRACE(::testing::Message() << "program starting with 0x" << std::hex
                                          << program->front());
        Memory memory = memory_with_program(*program);
        memory.store32(0x100, loaded_value);
        expect_identical_execution(memory, GetParam());
    }
}

TEST_P(DifferentialTest, StopPrograms) {
    using namespace rv::test::programs;
    for (const std::vector<uint32_t>* program :
         {&STORE_BEHIND_BREAKPOINT, &EXIT_42, &ILLEGAL_AFTER_ADD, &ILLEGAL_ON_WRONG_PATH,
          &LOAD_FAULT, &STORE_FAULT, &MISALIGNED_JUMP_TARGET, &BRANCH_BEHIND_STOP}) {
        SCOPED_TRACE(::testing::Message() << "program starting with 0x" << std::hex
                                          << program->front());
        expect_identical_execution(memory_with_program(*program), GetParam());
    }
    expect_identical_execution(memory_with_program(FETCH_PAST_END, 8), GetParam());
    expect_identical_execution(memory_with_program(FETCH_FAULT_ON_WRONG_PATH, 16), GetParam());
    expect_identical_execution(memory_with_program(INDEPENDENT_ADDS), GetParam(),
                               2);  // misaligned entry
}

TEST_P(DifferentialTest, UnknownSyscall) {
    expect_identical_execution(memory_with_program(rv::test::programs::UNKNOWN_SYSCALL),
                               GetParam());
}
