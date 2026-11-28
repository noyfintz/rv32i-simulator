#include <gtest/gtest.h>
#include "rv/predict/not_taken_predictor.hpp"

using namespace rv::predict;

TEST(NotTakenPredictorTest, AlwaysPredictsTheNextSequentialInstruction) {
    const NotTakenPredictor predictor;
    EXPECT_EQ(predictor.predict_next_pc(0), 4u);
    EXPECT_EQ(predictor.predict_next_pc(0x1000), 0x1004u);
}

TEST(NotTakenPredictorTest, UpdatesDoNotChangePredictions) {
    NotTakenPredictor predictor;
    predictor.update({0x1000, ControlKind::ConditionalBranch, true, 0x2000});
    predictor.update({0x1000, ControlKind::Jal, true, 0x2000});
    EXPECT_EQ(predictor.predict_next_pc(0x1000), 0x1004u);
}

TEST(NotTakenPredictorTest, IsNamedNotTaken) {
    EXPECT_EQ(NotTakenPredictor().name(), "not-taken");
}
