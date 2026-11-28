#include "rv/predict/bht_predictor.hpp"

#include <stdexcept>

namespace rv::predict {
    namespace {
        constexpr uint8_t WEAKLY_NOT_TAKEN = 1;
        constexpr uint8_t STRONGLY_TAKEN = 3;

        bool is_power_of_two(const std::size_t value) {
            return value != 0 && (value & (value - 1)) == 0;
        }

        std::size_t index(const uint32_t pc, const std::size_t entries) {
            return (pc >> 2) & (entries - 1);
        }
    }

    BhtPredictor::BhtPredictor(const std::size_t bht_entries, const std::size_t btb_entries) {
        if (!is_power_of_two(bht_entries) || !is_power_of_two(btb_entries)) {
            throw std::invalid_argument("BhtPredictor: table sizes must be powers of two");
        }
        counters_.assign(bht_entries, WEAKLY_NOT_TAKEN);
        btb_.assign(btb_entries, BtbEntry{});
    }

    uint32_t BhtPredictor::predict_next_pc(const uint32_t pc) const {
        const BtbEntry& entry = btb_[index(pc, btb_.size())];
        if (!entry.valid || entry.pc != pc) {
            return pc + 4;
        }
        if (entry.kind != ControlKind::ConditionalBranch) {
            return entry.target;
        }
        return counters_[index(pc, counters_.size())] >= 2 ? entry.target : pc + 4;
    }

    void BhtPredictor::update(const ResolvedControl& resolved) {
        if (resolved.kind == ControlKind::ConditionalBranch) {
            uint8_t& counter = counters_[index(resolved.pc, counters_.size())];
            if (resolved.taken && counter < STRONGLY_TAKEN) {
                ++counter;
            } else if (!resolved.taken && counter > 0) {
                --counter;
            }
        }
        if (resolved.taken) {
            btb_[index(resolved.pc, btb_.size())] =
                BtbEntry{true, resolved.pc, resolved.target, resolved.kind};
        }
    }

    std::string BhtPredictor::name() const { return "bht"; }
}
