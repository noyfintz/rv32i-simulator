#pragma once
#include <cstdint>
#include <memory>
#include <string>

// Branch prediction policies for the pipeline's fetch stage. A predictor only
// steers fetch; it never affects architectural state.
namespace rv::predict {
    enum class ControlKind : uint8_t { ConditionalBranch, Jal, Jalr };

    // Outcome of a control instruction as resolved in EX.
    struct ResolvedControl {
        uint32_t pc = 0;
        ControlKind kind = ControlKind::ConditionalBranch;
        bool taken = false;   // always true for JAL and JALR
        uint32_t target = 0;  // the resolved next PC when taken
    };

    class BranchPredictor {
    public:
        virtual ~BranchPredictor() = default;

        // Next fetch address for the instruction at pc, known only by its PC
        // (IF has not decoded it). Must not change predictor state.
        virtual uint32_t predict_next_pc(uint32_t pc) const = 0;

        // Trains the predictor with a resolved control instruction.
        virtual void update(const ResolvedControl& resolved) = 0;

        virtual std::string name() const = 0;
    };

    // "not-taken" or "bht" (default table sizes). Throws std::invalid_argument
    // for any other name.
    std::unique_ptr<BranchPredictor> make_predictor(const std::string& name);
}
