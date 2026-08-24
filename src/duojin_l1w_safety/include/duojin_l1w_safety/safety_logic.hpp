#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace duojin_l1w_safety
{

struct Command
{
    double forward = 0.0;
    double lateral = 0.0;
    double yawRate = 0.0;
};

inline bool finiteCommand(const Command &command)
{
    return std::isfinite(command.forward) && std::isfinite(command.lateral)
           && std::isfinite(command.yawRate);
}

inline double clearanceScale(double clearance,
                             double stopDistance,
                             double slowDistance)
{
    if (std::isnan(clearance) || clearance < 0.0
        || !std::isfinite(stopDistance) || !std::isfinite(slowDistance)
        || stopDistance < 0.0
        || slowDistance <= stopDistance) {
        return 0.0;
    }
    if (std::isinf(clearance))
        return 1.0;
    if (clearance <= stopDistance)
        return 0.0;
    if (clearance >= slowDistance)
        return 1.0;
    return std::clamp(
        (clearance - stopDistance) / (slowDistance - stopDistance), 0.0, 1.0);
}

inline double increasingQualityScale(double value,
                                     double stopValue,
                                     double fullSpeedValue)
{
    if (!std::isfinite(value) || !std::isfinite(stopValue)
        || !std::isfinite(fullSpeedValue) || stopValue < 0.0
        || fullSpeedValue <= stopValue) {
        return 0.0;
    }
    if (value <= stopValue)
        return 0.0;
    if (value >= fullSpeedValue)
        return 1.0;
    return std::clamp(
        (value - stopValue) / (fullSpeedValue - stopValue), 0.0, 1.0);
}

inline double decreasingQualityScale(double value,
                                     double fullSpeedValue,
                                     double stopValue)
{
    if (!std::isfinite(value) || value < 0.0
        || !std::isfinite(fullSpeedValue) || !std::isfinite(stopValue)
        || fullSpeedValue < 0.0 || stopValue <= fullSpeedValue) {
        return 0.0;
    }
    if (value <= fullSpeedValue)
        return 1.0;
    if (value >= stopValue)
        return 0.0;
    return std::clamp(
        (stopValue - value) / (stopValue - fullSpeedValue), 0.0, 1.0);
}

inline bool usableLaserRange(double range, double rangeMin, double rangeMax)
{
    if (!std::isfinite(rangeMin) || !std::isfinite(rangeMax)
        || rangeMin < 0.0 || rangeMax <= rangeMin) {
        return false;
    }
    if (std::isinf(range))
        return range > 0.0;
    return std::isfinite(range) && range >= rangeMin && range <= rangeMax;
}

inline bool validPointCloudLayout(std::uint32_t width,
                                  std::uint32_t height,
                                  std::uint32_t pointStep,
                                  std::uint32_t rowStep,
                                  std::size_t dataSize,
                                  std::uint64_t minimumPoints)
{
    if (width == 0 || height == 0 || pointStep == 0 || rowStep == 0
        || minimumPoints == 0) {
        return false;
    }
    const std::uint64_t points =
        static_cast<std::uint64_t>(width) * height;
    const std::uint64_t minimumRowBytes =
        static_cast<std::uint64_t>(pointStep) * width;
    const std::uint64_t payloadBytes =
        static_cast<std::uint64_t>(rowStep) * height;
    return points >= minimumPoints && rowStep >= minimumRowBytes
           && dataSize >= payloadBytes;
}

inline Command scaled(const Command &command, double scale)
{
    scale = std::clamp(scale, 0.0, 1.0);
    return {command.forward * scale,
            command.lateral * scale,
            command.yawRate * scale};
}

inline double rollFromQuaternion(double w, double x, double y, double z)
{
    return std::atan2(2.0 * (w * x + y * z),
                      1.0 - 2.0 * (x * x + y * y));
}

inline double pitchFromQuaternion(double w, double x, double y, double z)
{
    return std::asin(std::clamp(2.0 * (w * y - z * x), -1.0, 1.0));
}

}  // namespace duojin_l1w_safety
