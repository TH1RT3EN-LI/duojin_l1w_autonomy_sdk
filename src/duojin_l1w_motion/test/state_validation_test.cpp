#include "duojin_l1w_motion/state_validation.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <vector>

TEST(StateValidation, RejectsShortAndNonFiniteVectors)
{
    EXPECT_FALSE(duojin_l1w_motion::finiteVector({1.0F, 2.0F}, 3));
    EXPECT_FALSE(duojin_l1w_motion::finiteVector(
        {1.0F, std::numeric_limits<float>::quiet_NaN(), 3.0F}, 3));
    EXPECT_TRUE(duojin_l1w_motion::finiteVector({1.0F, 2.0F, 3.0F}, 3));
}

TEST(StateValidation, NormalizesSdkQuaternionInWxyzOrder)
{
    std::array<double, 4> output{};
    ASSERT_TRUE(duojin_l1w_motion::normalizedQuaternion(
        {2.0F, 0.0F, 0.0F, 0.0F}, &output));
    EXPECT_DOUBLE_EQ(output[0], 1.0);
    EXPECT_DOUBLE_EQ(output[1], 0.0);
    EXPECT_FALSE(duojin_l1w_motion::normalizedQuaternion(
        {0.0F, 0.0F, 0.0F, 0.0F}, &output));
}

TEST(StateValidation, ClampsEveryMotionAxis)
{
    const auto output = duojin_l1w_motion::clampCommand(
        {2.0, -1.0, 3.0}, 0.6, 0.3, 0.8);
    EXPECT_DOUBLE_EQ(output.forward, 0.6);
    EXPECT_DOUBLE_EQ(output.lateral, -0.3);
    EXPECT_DOUBLE_EQ(output.yawRate, 0.8);
}

TEST(StateValidation, LimitsOnlyCommandIncrease)
{
    const auto output = duojin_l1w_motion::limitCommandIncrease(
        {}, {0.6, -0.3, 0.8}, 0.8, 0.6, 1.0, 0.05);
    EXPECT_NEAR(output.forward, 0.04, 1e-12);
    EXPECT_NEAR(output.lateral, -0.03, 1e-12);
    EXPECT_NEAR(output.yawRate, 0.05, 1e-12);
}

TEST(StateValidation, AppliesReductionsAndStopsImmediately)
{
    const auto output = duojin_l1w_motion::limitCommandIncrease(
        {0.5, -0.2, 0.7}, {0.2, 0.0, 0.3}, 0.8, 0.6, 1.0, 0.05);
    EXPECT_DOUBLE_EQ(output.forward, 0.2);
    EXPECT_DOUBLE_EQ(output.lateral, 0.0);
    EXPECT_DOUBLE_EQ(output.yawRate, 0.3);
}

TEST(StateValidation, BrakesBeforeDirectionReversal)
{
    const auto output = duojin_l1w_motion::limitCommandIncrease(
        {0.03, -0.02, 0.04}, {-0.6, 0.3, -0.8}, 0.8, 0.6, 1.0, 0.05);
    EXPECT_DOUBLE_EQ(output.forward, 0.0);
    EXPECT_DOUBLE_EQ(output.lateral, 0.0);
    EXPECT_DOUBLE_EQ(output.yawRate, 0.0);
}
