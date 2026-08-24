#include "duojin_l1w_loop_closure/pose_graph_2d.hpp"

#include <gtest/gtest.h>

#include <Eigen/Core>

#include <cmath>
#include <limits>

namespace dlc = duojin_l1w_loop_closure;
constexpr double half_pi = 1.57079632679489661923;

TEST(PoseGraph2d, ComputesRelativePoseInSourceFrame)
{
    const auto relative = dlc::relativePose(
        {1.0, 2.0, half_pi},
        {1.0, 3.0, half_pi});
    EXPECT_NEAR(relative.x, 1.0, 1.0e-12);
    EXPECT_NEAR(relative.y, 0.0, 1.0e-12);
    EXPECT_NEAR(relative.yaw, 0.0, 1.0e-12);
}

TEST(PoseGraph2d, DistributesLoopClosureCorrectionAcrossTrajectory)
{
    dlc::PoseGraph2d graph;
    graph.addPose({0.0, 0.0, 0.0});
    graph.addPose({1.1, 0.0, 0.0});
    graph.addPose({2.2, 0.0, 0.0});
    graph.addPose({3.3, 0.0, 0.0});

    const Eigen::Matrix3d odometry_information =
        (Eigen::Vector3d(30.0, 30.0, 60.0)).asDiagonal();
    for (std::size_t index = 0; index + 1 < 4; ++index)
    {
        graph.addConstraint({
            index,
            index + 1,
            {1.1, 0.0, 0.0},
            odometry_information,
            false,
        });
    }
    graph.addConstraint({
        0,
        3,
        {3.0, 0.0, 0.0},
        (Eigen::Vector3d(300.0, 300.0, 600.0)).asDiagonal(),
        true,
    });

    const auto result = graph.optimize();

    EXPECT_TRUE(result.converged);
    EXPECT_LT(result.final_cost, result.initial_cost);
    EXPECT_NEAR(graph.poses().front().x, 0.0, 1.0e-12);
    EXPECT_NEAR(graph.poses().back().x, 3.0, 0.04);
    EXPECT_LT(graph.poses()[1].x, 1.1);
    EXPECT_LT(graph.poses()[2].x, 2.2);
}

TEST(PoseGraph2d, RejectsDisconnectedOrInvalidGraphs)
{
    dlc::PoseGraph2d graph;
    graph.addPose({0.0, 0.0, 0.0});
    graph.addPose({1.0, 0.0, 0.0});
    EXPECT_THROW(graph.optimize(), std::logic_error);

    dlc::PoseConstraint invalid;
    invalid.from = 0;
    invalid.to = 1;
    invalid.information(0, 0) = -1.0;
    EXPECT_THROW(graph.addConstraint(invalid), std::invalid_argument);
    EXPECT_THROW(
        graph.addPose(
            {std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}),
        std::invalid_argument);
}
