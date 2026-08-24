#include "duojin_l1w_loop_closure/keyframe_policy.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <vector>

namespace dlc = duojin_l1w_loop_closure;

TEST(KeyframePolicy, UsesMotionAndTimeWithoutOversampling)
{
    const dlc::TimedKeyframe last{{0.0, 0.0, 0.0}, 10.0, 0.0};
    const dlc::KeyframeSelectionPolicy policy;

    EXPECT_FALSE(dlc::shouldCreateKeyframe(
        last, {1.0, 0.0, 0.0}, 10.05, policy));
    EXPECT_TRUE(dlc::shouldCreateKeyframe(
        last, {0.50, 0.0, 0.0}, 10.20, policy));
    EXPECT_TRUE(dlc::shouldCreateKeyframe(
        last, {0.0, 0.0, 0.20}, 10.20, policy));
    EXPECT_TRUE(dlc::shouldCreateKeyframe(
        last, {0.0, 0.0, 0.0}, 12.0, policy));
}

TEST(KeyframePolicy, FindsSeparatedLoopCandidatesByTravelAndRadius)
{
    std::vector<dlc::TimedKeyframe> keyframes;
    for (std::size_t index = 0; index < 50; ++index)
    {
        keyframes.push_back({
            {static_cast<double>(index), 0.0, 0.0},
            static_cast<double>(index),
            static_cast<double>(index),
        });
    }
    keyframes[0].pose = {0.0, 0.0, 0.0};
    keyframes[5].pose = {0.3, 0.0, 0.0};
    keyframes[15].pose = {0.8, 0.0, 0.0};
    keyframes[49].pose = {0.2, 0.0, 0.0};

    dlc::LoopCandidatePolicy policy;
    policy.minimum_index_separation = 20;
    policy.candidate_index_separation = 10;
    policy.maximum_candidates = 3;
    const auto candidates =
        dlc::findLoopCandidates(keyframes, 49, policy);

    ASSERT_EQ(candidates.size(), 2U);
    EXPECT_EQ(candidates[0], 5U);
    EXPECT_EQ(candidates[1], 15U);
}

TEST(KeyframePolicy, RejectsInvalidInput)
{
    dlc::KeyframeSelectionPolicy selection;
    selection.maximum_interval = selection.minimum_interval;
    EXPECT_THROW(dlc::validatePolicy(selection), std::invalid_argument);

    std::vector<dlc::TimedKeyframe> keyframes{
        {{0.0, 0.0, 0.0}, 0.0, 0.0},
    };
    dlc::LoopCandidatePolicy candidates;
    candidates.search_radius =
        std::numeric_limits<double>::quiet_NaN();
    EXPECT_THROW(
        dlc::findLoopCandidates(keyframes, 0, candidates),
        std::invalid_argument);
}
