#pragma once

#include <tf2/LinearMath/Transform.h>

#include <algorithm>
#include <cmath>

namespace duojin_l1w_localization
{

inline tf2::Transform mapToOdom(const tf2::Transform &mapToBase,
                                const tf2::Transform &odomToBase)
{
    return mapToBase * odomToBase.inverse();
}

inline bool isValidTransform(const tf2::Transform &transform)
{
    const auto &origin = transform.getOrigin();
    const auto &rotation = transform.getRotation();
    return std::isfinite(origin.x()) && std::isfinite(origin.y())
           && std::isfinite(origin.z()) && std::isfinite(rotation.x())
           && std::isfinite(rotation.y()) && std::isfinite(rotation.z())
           && std::isfinite(rotation.w()) && rotation.length2() > 1e-12;
}

inline double translationDistance(const tf2::Transform &first,
                                  const tf2::Transform &second)
{
    return (first.getOrigin() - second.getOrigin()).length();
}

inline double rotationDistance(const tf2::Transform &first,
                               const tf2::Transform &second)
{
    return first.getRotation().angleShortestPath(second.getRotation());
}

inline tf2::Transform interpolateTransform(const tf2::Transform &current,
                                           const tf2::Transform &target,
                                           double alpha)
{
    const double weight = std::clamp(alpha, 0.0, 1.0);
    const auto origin =
        current.getOrigin().lerp(target.getOrigin(), weight);
    auto rotation =
        current.getRotation().slerp(target.getRotation(), weight);
    rotation.normalize();
    return tf2::Transform(rotation, origin);
}

}  // namespace duojin_l1w_localization
