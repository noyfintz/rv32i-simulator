#pragma once
#include <cstdint>
#include <memory>
#include <optional>

#include "rv/arch/register_file.hpp"
#include "rv/mem/memory.hpp"
#include "rv/predict/bht_predictor.hpp"
#include "rv/predict/branch_predictor.hpp"
#include "rv/sim/functional_sim.hpp"
#include "rv/sim/stop.hpp"
#include "rv/timing/pipeline_registers.hpp"

namespace rv::sim {
    struct PipelineConfig {
        // true: EX/MEM->EX and MEM/WB->EX forwarding, one-cycle load-use stall.
        // false: the no-forwarding baseline (wait in ID until the producer
        // writes back).
        bool forwarding = true;
    };

    struct PipelineCounters {
        uint64_t cycles = 0;
        // Cycles in which ID held its instruction because of a data hazard. This
        // includes an instruction that never retires because an older one stops
        // the run, so it is not necessarily the number of extra cycles the
        // program took.
        uint64_t stall_cycles = 0;
        // Redirects in EX (mispredicted next PC), each squashing up to two
        // instructions. Includes a redirect by an instruction that never
        // retires because an older one stops the run.
        uint64_t flushes = 0;
        // Retired instructions only, counted in WB. A misprediction is a
        // predicted next PC (chosen in IF) that differs from the resolved one.
        uint64_t branches = 0;  // conditional branches
        uint64_t branch_mispredictions = 0;
        uint64_t jumps = 0;  // JAL and JALR
        uint64_t jump_mispredictions = 0;
    };

    /**
     * Cycle-accurate five-stage RV32I pipeline (IF, ID, EX, MEM, WB), in order,
     * single issue. Uses the same decoder, execute() and memory helpers as
     * FunctionalSim and must leave identical architectural state.
     *
     * Each cycle computes the next pipeline registers from the current ones,
     * evaluating WB, MEM, EX, ID, IF in that order. WB writes the register file
     * before ID reads it in the same cycle.
     *
     * Memory is ideal: every access completes in one cycle, and fetch, load and
     * store use independent ports, so there are no structural stalls. Loads read
     * memory in MEM; stores write it in WB (a deliberate modelling choice, like
     * a one-entry store buffer drained at retirement), which makes WB the only
     * stage with architectural side effects: register writes, stores, the
     * architectural PC, retirement and stops. Any stop therefore leaves exactly
     * the state after the last retired instruction, as in FunctionalSim.
     * Self-modifying code is not supported (no FENCE.I).
     *
     * The caller owns the memory and must keep it alive for the simulator's
     * lifetime.
     */
    class PipelineSim {
    public:
        // predictor must not be null (std::invalid_argument).
        explicit PipelineSim(mem::Memory& memory, uint32_t entry_pc = 0, PipelineConfig config = {},
                             std::unique_ptr<predict::BranchPredictor> predictor =
                                 std::make_unique<predict::BhtPredictor>());

        // Advances one clock cycle. Returns nullopt while running, otherwise
        // why the simulator halted. Once halted, returns the same StopInfo
        // without advancing.
        std::optional<StopInfo> step_cycle();

        // Runs cycles until the program stops or instruction_limit more
        // instructions have retired in this call. Stopping at the limit keeps
        // all in-flight instructions: run() can be called again to resume.
        StopInfo run(uint64_t instruction_limit = FunctionalSim::DEFAULT_INSTRUCTION_LIMIT);

        // Architectural PC: the next instruction to retire (the stopping
        // instruction after a stop). Not the fetch PC.
        uint32_t pc() const { return pc_; }
        uint64_t instructions_retired() const { return instructions_retired_; }
        const arch::RegisterFile& registers() const { return registers_; }
        const PipelineCounters& counters() const { return counters_; }
        const timing::PipelineState& state() const { return state_; }
        const PipelineConfig& config() const { return config_; }
        const predict::BranchPredictor& predictor() const { return *predictor_; }

    private:
        std::optional<StopInfo> write_back(const timing::MemWb& retiring);
        StopInfo halt(const StopInfo& stop);

        mem::Memory& memory_;
        PipelineConfig config_;
        std::unique_ptr<predict::BranchPredictor> predictor_;
        arch::RegisterFile registers_;
        timing::PipelineState state_;
        uint32_t pc_;
        uint64_t instructions_retired_ = 0;
        PipelineCounters counters_;
        std::optional<StopInfo> halted_;
    };
}
