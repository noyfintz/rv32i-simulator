#include "rv/predict/branch_predictor.hpp"

#include <stdexcept>

#include "rv/predict/bht_predictor.hpp"
#include "rv/predict/not_taken_predictor.hpp"

namespace rv::predict {
    std::unique_ptr<BranchPredictor> make_predictor(const std::string& name) {
        if (name == "not-taken") {
            return std::make_unique<NotTakenPredictor>();
        }
        if (name == "bht") {
            return std::make_unique<BhtPredictor>();
        }
        throw std::invalid_argument("unknown predictor '" + name + "'");
    }
}
