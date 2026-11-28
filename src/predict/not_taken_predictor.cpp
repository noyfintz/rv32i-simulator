#include "rv/predict/not_taken_predictor.hpp"

namespace rv::predict {
    uint32_t NotTakenPredictor::predict_next_pc(const uint32_t pc) const { return pc + 4; }

    void NotTakenPredictor::update(const ResolvedControl&) {}

    std::string NotTakenPredictor::name() const { return "not-taken"; }
}
