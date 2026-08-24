#include "duojin_l1w_safety/safety_logic.hpp"

#include <gtest/gtest.h>

#include <cmath>

TEST(SafetyLogic, FailsClosedForInvalidClearance)
{
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::clearanceScale(NAN, 0.5, 1.0), 0.0);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::clearanceScale(0.7, 1.0, 0.5), 0.0);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::clearanceScale(INFINITY, 0.5, 1.0), 1.0);
}

TEST(SafetyLogic, ScalesInsideApproachZone)
{
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::clearanceScale(0.5, 0.5, 1.0), 0.0);
    EXPECT_NEAR(
        duojin_l1w_safety::clearanceScale(0.75, 0.5, 1.0), 0.5, 1e-12);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::clearanceScale(1.0, 0.5, 1.0), 1.0);
}

TEST(SafetyLogic, RejectsNonFiniteAndScalesAllAxes)
{
    const duojin_l1w_safety::Command invalid{NAN, 0.0, 0.0};
    EXPECT_FALSE(duojin_l1w_safety::finiteCommand(invalid));
    const auto output =
        duojin_l1w_safety::scaled({0.6, -0.2, 0.4}, 0.25);
    EXPECT_NEAR(output.forward, 0.15, 1e-12);
    EXPECT_NEAR(output.lateral, -0.05, 1e-12);
    EXPECT_NEAR(output.yawRate, 0.10, 1e-12);
}

TEST(SafetyLogic, ScalesCommandsAsLocalizationQualityDegrades)
{
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::decreasingQualityScale(0.20, 0.20, 0.35),
        1.0);
    EXPECT_NEAR(
        duojin_l1w_safety::decreasingQualityScale(0.275, 0.20, 0.35),
        0.5,
        1e-12);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::decreasingQualityScale(0.35, 0.20, 0.35),
        0.0);

    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::increasingQualityScale(0.55, 0.55, 0.75),
        0.0);
    EXPECT_NEAR(
        duojin_l1w_safety::increasingQualityScale(0.65, 0.55, 0.75),
        0.5,
        1e-12);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::increasingQualityScale(0.75, 0.55, 0.75),
        1.0);
}

TEST(SafetyLogic, FailsClosedForInvalidLocalizationQuality)
{
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::decreasingQualityScale(NAN, 0.20, 0.35),
        0.0);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::increasingQualityScale(
            INFINITY, 0.55, 0.75),
        0.0);
    EXPECT_DOUBLE_EQ(
        duojin_l1w_safety::increasingQualityScale(0.65, 0.75, 0.55),
        0.0);
}

TEST(SafetyLogic, TreatsPositiveInfinityAsObservedFreeSpace)
{
    EXPECT_TRUE(
        duojin_l1w_safety::usableLaserRange(INFINITY, 0.5, 8.5));
    EXPECT_TRUE(
        duojin_l1w_safety::usableLaserRange(2.0, 0.5, 8.5));
    EXPECT_FALSE(
        duojin_l1w_safety::usableLaserRange(-INFINITY, 0.5, 8.5));
    EXPECT_FALSE(
        duojin_l1w_safety::usableLaserRange(NAN, 0.5, 8.5));
    EXPECT_FALSE(
        duojin_l1w_safety::usableLaserRange(0.2, 0.5, 8.5));
}

TEST(SafetyLogic, ValidatesRawPointCloudLayoutAndDensity)
{
    EXPECT_TRUE(duojin_l1w_safety::validPointCloudLayout(
        100, 2, 16, 1600, 3200, 100));
    EXPECT_FALSE(duojin_l1w_safety::validPointCloudLayout(
        20, 2, 16, 320, 640, 100));
    EXPECT_FALSE(duojin_l1w_safety::validPointCloudLayout(
        100, 2, 16, 1000, 2000, 100));
    EXPECT_FALSE(duojin_l1w_safety::validPointCloudLayout(
        100, 2, 16, 1600, 1000, 100));
}
