#include <gtest/gtest.h>
#include "rv/predict/bht_predictor.hpp"

#include <memory>
#include <stdexcept>

using namespace rv::predict;

namespace {
    constexpr uint32_t BRANCH_PC = 0x1000;
    constexpr uint32_t TARGET = 0x2000;

    ResolvedControl branch(const bool taken, const uint32_t pc = BRANCH_PC,
                           const uint32_t target = TARGET) {
        return {pc, ControlKind::ConditionalBranch, taken, taken ? target : pc + 4};
    }
}

TEST(BhtPredictorTest, PredictsTheNextSequentialInstructionOnABtbMiss) {
    const BhtPredictor predictor;
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), BRANCH_PC + 4);
}

TEST(BhtPredictorTest, OneTakenOutcomeMakesABranchPredictedTaken) {
    // Counters start weakly not taken (1); one taken outcome moves to 2.
    BhtPredictor predictor;
    predictor.update(branch(true));
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), TARGET);
}

TEST(BhtPredictorTest, CounterSaturatesAtStronglyTaken) {
    BhtPredictor predictor;
    for (int i = 0; i < 4; ++i) {
        predictor.update(branch(true));  // 1 -> 2 -> 3 -> 3 -> 3
    }
    predictor.update(branch(false));  // 3 -> 2: still taken
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), TARGET);
    predictor.update(branch(false));  // 2 -> 1
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), BRANCH_PC + 4);
}

TEST(BhtPredictorTest, CounterSaturatesAtStronglyNotTaken) {
    BhtPredictor predictor;
    predictor.update(branch(true));  // 1 -> 2, BTB entry inserted
    for (int i = 0; i < 4; ++i) {
        predictor.update(branch(false));  // 2 -> 1 -> 0 -> 0 -> 0
    }
    predictor.update(branch(true));  // 0 -> 1: still not taken
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), BRANCH_PC + 4);
    predictor.update(branch(true));  // 1 -> 2
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), TARGET);
}

TEST(BhtPredictorTest, NotTakenOutcomePreservesAnExistingBtbEntry) {
    // After 1 -> 2 -> 3 and one not-taken (3 -> 2) the counter still predicts
    // taken, so the target can only come from the preserved BTB entry.
    BhtPredictor predictor;
    predictor.update(branch(true));
    predictor.update(branch(true));
    predictor.update(branch(false));
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), TARGET);
}

TEST(BhtPredictorTest, NotTakenOutcomesTrainTheCounterWithoutInsertingIntoTheBtb) {
    BhtPredictor predictor;
    predictor.update(branch(false));  // counter 1 -> 0, no BTB entry
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), BRANCH_PC + 4);
    predictor.update(branch(true));  // counter 0 -> 1, BTB entry inserted
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), BRANCH_PC + 4);
    predictor.update(branch(true));  // counter 1 -> 2
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), TARGET);
}

TEST(BhtPredictorTest, JumpsArePredictedFromTheBtbAfterOneExecution) {
    BhtPredictor predictor;
    predictor.update({BRANCH_PC, ControlKind::Jal, true, TARGET});
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), TARGET);
}

TEST(BhtPredictorTest, JalrPredictsItsLastTarget) {
    BhtPredictor predictor;
    predictor.update({BRANCH_PC, ControlKind::Jalr, true, 0x3000});
    predictor.update({BRANCH_PC, ControlKind::Jalr, true, 0x4000});
    EXPECT_EQ(predictor.predict_next_pc(BRANCH_PC), 0x4000u);
}

TEST(BhtPredictorTest, BranchesWithTheSameBhtIndexShareACounter) {
    // Four BHT entries: 0x0 and 0x10 both map to entry 0.
    BhtPredictor predictor(4, 64);
    predictor.update(branch(true, 0x10, 0x80));  // shared counter 1 -> 2, BTB has 0x10
    EXPECT_EQ(predictor.predict_next_pc(0x10), 0x80u);
    predictor.update(branch(false, 0x0));  // shared counter 2 -> 1
    EXPECT_EQ(predictor.predict_next_pc(0x10), 0x14u);  // 0x10 now predicted not taken
}

TEST(BhtPredictorTest, BtbConflictReplacesTheEntryAndFullTagsPreventFalseHits) {
    // Four BTB entries: 0x0, 0x10 and 0x20 all map to entry 0.
    BhtPredictor predictor(256, 4);
    predictor.update({0x0, ControlKind::Jal, true, 0x100});
    predictor.update({0x10, ControlKind::Jal, true, 0x200});
    EXPECT_EQ(predictor.predict_next_pc(0x0), 0x4u);  // replaced: miss
    EXPECT_EQ(predictor.predict_next_pc(0x10), 0x200u);
    EXPECT_EQ(predictor.predict_next_pc(0x20), 0x24u);  // same index, different tag
}

TEST(BhtPredictorTest, RejectsTableSizesThatAreNotPowersOfTwo) {
    EXPECT_THROW(BhtPredictor(0, 64), std::invalid_argument);
    EXPECT_THROW(BhtPredictor(100, 64), std::invalid_argument);
    EXPECT_THROW(BhtPredictor(256, 3), std::invalid_argument);
    EXPECT_NO_THROW(BhtPredictor(1, 1));
}

TEST(BhtPredictorTest, IsNamedBht) { EXPECT_EQ(BhtPredictor().name(), "bht"); }

TEST(BhtPredictorTest, FactoryCreatesEachPolicyByName) {
    const std::unique_ptr<BranchPredictor> not_taken = make_predictor("not-taken");
    const std::unique_ptr<BranchPredictor> bht = make_predictor("bht");
    ASSERT_NE(not_taken, nullptr);
    ASSERT_NE(bht, nullptr);
    EXPECT_EQ(not_taken->name(), "not-taken");
    EXPECT_EQ(bht->name(), "bht");
    EXPECT_THROW(make_predictor("gshare"), std::invalid_argument);
}
