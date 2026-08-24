#include "duojin_l1w_loop_closure/keyframe_policy.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <vector>

namespace duojin_l1w_loop_closure
{
namespace
{

bool finitePose(const Pose2d &pose)
{
    return std::isfinite(pose.x)
           && std::isfinite(pose.y)
           && std::isfinite(pose.yaw);
}

void validateKeyframe(const TimedKeyframe &keyframe)
{
    if (!finitePose(keyframe.pose)
        || !std::isfinite(keyframe.stamp_seconds)
        || !std::isfinite(keyframe.cumulative_distance)
        || keyframe.cumulative_distance < 0.0)
    {
        throw std::invalid_argument("keyframe values must be finite and valid");
    }
}

}  // namespace

void validatePolicy(const KeyframeSelectionPolicy &policy)
{
    if (!std::isfinite(policy.minimum_translation)
        || policy.minimum_translation <= 0.0
        || !std::isfinite(policy.minimum_rotation)
        || policy.minimum_rotation <= 0.0
        || !std::isfinite(policy.minimum_interval)
        || policy.minimum_interval < 0.0
        || !std::isfinite(policy.maximum_interval)
        || policy.maximum_interval <= policy.minimum_interval)
    {
        throw std::invalid_argument(
            "keyframe selection thresholds are invalid");
    }
}

void validatePolicy(const LoopCandidatePolicy &policy)
{
    if (!std::isfinite(policy.search_radius)
        || policy.search_radius <= 0.0
        || !std::isfinite(policy.minimum_path_separation)
        || policy.minimum_path_separation <= 0.0
        || policy.minimum_index_separation == 0
        || policy.candidate_index_separation == 0
        || policy.maximum_candidates == 0)
    {
        throw std::invalid_argument(
            "loop candidate thresholds are invalid");
    }
}

bool shouldCreateKeyframe(
    const TimedKeyframe &last,
    const Pose2d &current_pose,
    double current_stamp_seconds,
    const KeyframeSelectionPolicy &policy)
{
    validatePolicy(policy);
    validateKeyframe(last);
    if (!finitePose(current_pose)
        || !std::isfinite(current_stamp_seconds)
        || current_stamp_seconds < last.stamp_seconds)
    {
        throw std::invalid_argument("current pose timestamp is invalid");
    }

    const double elapsed = current_stamp_seconds - last.stamp_seconds;
    if (elapsed < policy.minimum_interval)
        return false;
    if (elapsed >= policy.maximum_interval)
        return true;

    const double translation = std::hypot(
        current_pose.x - last.pose.x,
        current_pose.y - last.pose.y);
    const double rotation = std::abs(normalizeAngle(
        current_pose.yaw - last.pose.yaw));
    return translation >= policy.minimum_translation
           || rotation >= policy.minimum_rotation;
}

std::vector<std::size_t> findLoopCandidates(
    const std::vector<TimedKeyframe> &keyframes,
    std::size_t current_index,
    const LoopCandidatePolicy &policy)
{
    validatePolicy(policy);
    if (current_index >= keyframes.size())
        throw std::out_of_range("current keyframe index is out of range");
    for (const auto &keyframe : keyframes)
        validateKeyframe(keyframe);

    const auto &current = keyframes[current_index];
    struct Candidate
    {
        std::size_t index;
        double squared_distance;
    };
    std::vector<Candidate> candidates;
    for (std::size_t index = 0; index < current_index; ++index)
    {
        if (current_index - index < policy.minimum_index_separation)
            continue;
        const double path_separation =
            current.cumulative_distance
            - keyframes[index].cumulative_distance;
        if (path_separation < policy.minimum_path_separation)
            continue;
        const double dx = current.pose.x - keyframes[index].pose.x;
        const double dy = current.pose.y - keyframes[index].pose.y;
        const double squared_distance = dx * dx + dy * dy;
        if (squared_distance
            > policy.search_radius * policy.search_radius)
        {
            continue;
        }
        candidates.push_back({index, squared_distance});
    }
    std::sort(
        candidates.begin(),
        candidates.end(),
        [](const Candidate &left, const Candidate &right) {
            if (left.squared_distance != right.squared_distance)
                return left.squared_distance < right.squared_distance;
            return left.index < right.index;
        });

    std::vector<std::size_t> selected;
    for (const auto &candidate : candidates)
    {
        const bool sufficiently_distinct = std::all_of(
            selected.begin(),
            selected.end(),
            [&](std::size_t index) {
                const auto separation =
                    index > candidate.index
                    ? index - candidate.index
                    : candidate.index - index;
                return separation >= policy.candidate_index_separation;
            });
        if (!sufficiently_distinct)
            continue;
        selected.push_back(candidate.index);
        if (selected.size() >= policy.maximum_candidates)
            break;
    }
    return selected;
}

}  // namespace duojin_l1w_loop_closure
