#pragma once
#include "rv/predict/branch_predictor.hpp"

namespace rv::predict {
    // Static baseline: always predicts pc + 4 and learns nothing.
    class NotTakenPredictor final : public BranchPredictor {
    public:
        uint32_t predict_next_pc(uint32_t pc) const override;
        void update(const ResolvedControl& resolved) override;
        std::string name() const override;
    };
}
