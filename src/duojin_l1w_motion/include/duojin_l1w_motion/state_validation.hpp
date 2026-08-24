#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace duojin_l1w_motion
{

struct Command
{
    double forward = 0.0;
    double lateral = 0.0;
    double yawRate = 0.0;
};

inline bool finiteVector(const std::vector<float> &values, std::size_t expected)
{
    return values.size() >= expected
           && std::all_of(values.begin(),
                          values.begin() + static_cast<std::ptrdiff_t>(expected),
                          [](float value) { return std::isfinite(value); });
}

inline bool normalizedQuaternion(const std::vector<float> &values,
                                 std::array<double, 4> *output)
{
    if (!output || !finiteVector(values, 4))
        return false;
    const double norm = std::sqrt(
        static_cast<double>(values[0]) * values[0]
        + static_cast<double>(values[1]) * values[1]
        + static_cast<double>(values[2]) * values[2]
        + static_cast<double>(values[3]) * values[3]);
    if (!std::isfinite(norm) || norm < 1e-6)
        return false;
    *output = {
        values[0] / norm,
        values[1] / norm,
        values[2] / norm,
        values[3] / norm,
    };
    return true;
}

inline bool finiteCommand(const Command &command)
{
    return std::isfinite(command.forward)
           && std::isfinite(command.lateral)
           && std::isfinite(command.yawRate);
}

inline Command clampCommand(const Command &command,
                            double maximumForward,
                            double maximumLateral,
                            double maximumYawRate)
{
    return {
        std::clamp(command.forward, -maximumForward, maximumForward),
        std::clamp(command.lateral, -maximumLateral, maximumLateral),
        std::clamp(command.yawRate, -maximumYawRate, maximumYawRate),
    };
}

inline double limitAxisIncrease(double current,
                                double target,
                                double maximumRate,
                                double period)
{
    if (!std::isfinite(current) || !std::isfinite(target)
        || !std::isfinite(maximumRate) || !std::isfinite(period)
        || maximumRate <= 0.0 || period <= 0.0) {
        return 0.0;
    }

    constexpr double zeroTolerance = 1.0e-9;
    if (std::abs(target) <= zeroTolerance)
        return 0.0;

    const double maximumStep = maximumRate * period;
    if (current * target < 0.0) {
        const double remaining =
            std::max(0.0, std::abs(current) - maximumStep);
        return std::copysign(remaining, current);
    }

    if (std::abs(target) <= std::abs(current))
        return target;

    const double limitedMagnitude =
        std::min(std::abs(target), std::abs(current) + maximumStep);
    return std::copysign(limitedMagnitude, target);
}

inline Command limitCommandIncrease(const Command &current,
                                    const Command &target,
                                    double maximumForwardRate,
                                    double maximumLateralRate,
                                    double maximumYawRate,
                                    double period)
{
    return {
        limitAxisIncrease(
            current.forward, target.forward, maximumForwardRate, period),
        limitAxisIncrease(
            current.lateral, target.lateral, maximumLateralRate, period),
        limitAxisIncrease(
            current.yawRate, target.yawRate, maximumYawRate, period),
    };
}

}  // namespace duojin_l1w_motion
