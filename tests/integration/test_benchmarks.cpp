#include <gtest/gtest.h>
#include "rv/io/loader.hpp"
#include "rv/sim/functional_sim.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

using namespace rv::sim;
using rv::mem::Memory;

namespace {
    constexpr uint32_t SP = 2;

    // benchmarks/link.ld asserts that code, data and .bss end below this
    // address; the stack must never grow down into it.
    constexpr uint32_t PROGRAM_REGION_END = 0x10000;

    struct BenchmarkRun {
        StopInfo stop;
        uint64_t instructions_retired = 0;
        uint32_t lowest_stack_pointer = 0;
    };

    // Steps one instruction at a time to record the stack low-water mark.
    BenchmarkRun run_benchmark(const std::string& name) {
        Memory memory;
        const rv::io::LoadedProgram program =
            rv::io::load_flat_binary(memory, std::string(RV_BENCHMARK_DIR) + "/" + name + ".bin");
        FunctionalSim sim(memory, program.entry_pc);

        BenchmarkRun run;
        run.lowest_stack_pointer = sim.registers().read(SP);
        std::optional<StopInfo> stop;
        for (uint64_t step = 0; step < FunctionalSim::DEFAULT_INSTRUCTION_LIMIT && !stop; ++step) {
            stop = sim.step();
            run.lowest_stack_pointer = std::min(run.lowest_stack_pointer, sim.registers().read(SP));
        }
        run.stop = stop.value_or(StopInfo{});
        run.instructions_retired = sim.instructions_retired();
        return run;
    }

    // Self-checking programs exit with 0 on success. The retired-instruction
    // floor shows the compiler did not fold the workload away.
    void expect_successful_run(const BenchmarkRun& run, const uint64_t minimum_retired) {
        EXPECT_EQ(run.stop.reason, StopReason::Exit) << describe(run.stop);
        EXPECT_EQ(run.stop.exit_code, 0u) << describe(run.stop);
        EXPECT_GT(run.instructions_retired, minimum_retired);
        EXPECT_GT(run.lowest_stack_pointer, PROGRAM_REGION_END);
    }
}

TEST(BenchmarkTest, SumLoop) {
    // 1000 iterations, at least two instructions each.
    expect_successful_run(run_benchmark("sum_loop"), 2000);
}

TEST(BenchmarkTest, RecursiveFibonacci) {
    // fibonacci(20) makes 21891 calls.
    expect_successful_run(run_benchmark("fibonacci"), 21891);
}

TEST(BenchmarkTest, BubbleSort) {
    // 64 pseudo-random values: up to 2016 compare-and-swap steps.
    expect_successful_run(run_benchmark("bubble_sort"), 2016);
}
