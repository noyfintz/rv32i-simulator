#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "rv/predict/branch_predictor.hpp"

namespace rv::predict {
    /**
     * Dynamic predictor: a branch history table (BHT) of 2-bit saturating
     * counters for direction and a direct-mapped branch target buffer (BTB) for
     * targets. Both are indexed by (pc >> 2) modulo their size.
     *
     * - BHT: untagged, so branches whose index bits match share a counter
     *   (aliasing). Counters start at 1 (weakly not taken); >= 2 predicts taken.
     * - BTB: each entry holds a full-PC tag, the target and the instruction kind.
     *   Only taken control instructions are inserted, so a non-control
     *   instruction never hits. A conflict replaces the previous entry.
     *
     * Prediction: BTB miss -> pc + 4. Hit on JAL/JALR -> the stored (last)
     * target. Hit on a conditional branch -> the target if the BHT counter
     * predicts taken, otherwise pc + 4.
     */
    class BhtPredictor final : public BranchPredictor {
    public:
        static constexpr std::size_t DEFAULT_BHT_ENTRIES = 256;
        static constexpr std::size_t DEFAULT_BTB_ENTRIES = 64;

        // Throws std::invalid_argument unless both sizes are powers of two.
        explicit BhtPredictor(std::size_t bht_entries = DEFAULT_BHT_ENTRIES,
                              std::size_t btb_entries = DEFAULT_BTB_ENTRIES);

        uint32_t predict_next_pc(uint32_t pc) const override;
        void update(const ResolvedControl& resolved) override;
        std::string name() const override;

    private:
        struct BtbEntry {
            bool valid = false;
            uint32_t pc = 0;
            uint32_t target = 0;
            ControlKind kind = ControlKind::ConditionalBranch;
        };

        std::vector<uint8_t> counters_;
        std::vector<BtbEntry> btb_;
    };
}
