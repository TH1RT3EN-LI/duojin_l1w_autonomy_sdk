#include "duojin_l1w_localization/transform_math.hpp"

#include <gtest/gtest.h>
#include <tf2/LinearMath/Quaternion.h>

namespace
{

constexpr double kTolerance = 1e-9;

TEST(TransformMath, RecoversMapToOdom)
{
    tf2::Quaternion mapRotation;
    mapRotation.setRPY(0.0, 0.0, 0.4);
    const tf2::Transform mapToOdom(mapRotation, tf2::Vector3(4.0, -2.0, 0.0));

    tf2::Quaternion odomRotation;
    odomRotation.setRPY(0.0, 0.0, -0.2);
    const tf2::Transform odomToBase(
        odomRotation, tf2::Vector3(1.5, 0.25, 0.1));
    const tf2::Transform mapToBase = mapToOdom * odomToBase;

    const auto result =
        duojin_l1w_localization::mapToOdom(mapToBase, odomToBase);

    EXPECT_NEAR(result.getOrigin().x(), mapToOdom.getOrigin().x(), kTolerance);
    EXPECT_NEAR(result.getOrigin().y(), mapToOdom.getOrigin().y(), kTolerance);
    EXPECT_NEAR(result.getOrigin().z(), mapToOdom.getOrigin().z(), kTolerance);
    EXPECT_NEAR(result.getRotation().angleShortestPath(mapRotation), 0.0, kTolerance);
}

TEST(TransformMath, IdentityOdomLeavesLocalizationObservationUnchanged)
{
    tf2::Quaternion rotation;
    rotation.setRPY(0.1, -0.2, 0.3);
    const tf2::Transform mapToBase(rotation, tf2::Vector3(2.0, 3.0, 0.4));

    const auto result =
        duojin_l1w_localization::mapToOdom(mapToBase, tf2::Transform::getIdentity());

    EXPECT_NEAR(result.getOrigin().x(), 2.0, kTolerance);
    EXPECT_NEAR(result.getOrigin().y(), 3.0, kTolerance);
    EXPECT_NEAR(result.getOrigin().z(), 0.4, kTolerance);
    EXPECT_NEAR(result.getRotation().angleShortestPath(rotation), 0.0, kTolerance);
}

TEST(TransformMath, InterpolatesCorrectionWithoutOvershoot)
{
    tf2::Quaternion startRotation;
    startRotation.setRPY(0.0, 0.0, 0.0);
    const tf2::Transform start(startRotation, tf2::Vector3(0.0, 0.0, 0.0));
    tf2::Quaternion targetRotation;
    targetRotation.setRPY(0.0, 0.0, 1.0);
    const tf2::Transform target(targetRotation, tf2::Vector3(4.0, -2.0, 1.0));

    const auto result =
        duojin_l1w_localization::interpolateTransform(start, target, 0.25);

    EXPECT_NEAR(result.getOrigin().x(), 1.0, kTolerance);
    EXPECT_NEAR(result.getOrigin().y(), -0.5, kTolerance);
    EXPECT_NEAR(result.getOrigin().z(), 0.25, kTolerance);
    EXPECT_NEAR(
        duojin_l1w_localization::rotationDistance(start, result),
        0.25,
        kTolerance);
}

TEST(TransformMath, ReportsCorrectionJumpMagnitude)
{
    tf2::Quaternion firstRotation;
    firstRotation.setRPY(0.0, 0.0, -0.2);
    const tf2::Transform first(firstRotation, tf2::Vector3(1.0, 2.0, 0.0));
    tf2::Quaternion secondRotation;
    secondRotation.setRPY(0.0, 0.0, 0.4);
    const tf2::Transform second(secondRotation, tf2::Vector3(4.0, 6.0, 0.0));

    EXPECT_NEAR(
        duojin_l1w_localization::translationDistance(first, second),
        5.0,
        kTolerance);
    EXPECT_NEAR(
        duojin_l1w_localization::rotationDistance(first, second),
        0.6,
        kTolerance);
    EXPECT_TRUE(duojin_l1w_localization::isValidTransform(second));
}

}  // namespace
