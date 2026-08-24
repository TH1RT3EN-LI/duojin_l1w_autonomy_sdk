#pragma once

#include "duojin_l1w_loop_closure/pose_graph_2d.hpp"

#include <cstddef>
#include <vector>

namespace duojin_l1w_loop_closure
{

struct TimedKeyframe
{
    Pose2d pose;
    double stamp_seconds = 0.0;
    double cumulative_distance = 0.0;
};

struct KeyframeSelectionPolicy
{
    double minimum_translation = 0.50;
    double minimum_rotation = 0.20;
    double minimum_interval = 0.10;
    double maximum_interval = 2.0;
};

struct LoopCandidatePolicy
{
    double search_radius = 2.0;
    double minimum_path_separation = 8.0;
    std::size_t minimum_index_separation = 30;
    std::size_t candidate_index_separation = 10;
    std::size_t maximum_candidates = 5;
};

void validatePolicy(const KeyframeSelectionPolicy &policy);
void validatePolicy(const LoopCandidatePolicy &policy);

bool shouldCreateKeyframe(
    const TimedKeyframe &last,
    const Pose2d &current_pose,
    double current_stamp_seconds,
    const KeyframeSelectionPolicy &policy);

std::vector<std::size_t> findLoopCandidates(
    const std::vector<TimedKeyframe> &keyframes,
    std::size_t current_index,
    const LoopCandidatePolicy &policy);

}  // namespace duojin_l1w_loop_closure
