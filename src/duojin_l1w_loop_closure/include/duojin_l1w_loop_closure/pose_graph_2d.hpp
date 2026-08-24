#pragma once

#include <Eigen/Core>

#include <cstddef>
#include <vector>

namespace duojin_l1w_loop_closure
{

struct Pose2d
{
    double x = 0.0;
    double y = 0.0;
    double yaw = 0.0;
};

struct PoseConstraint
{
    std::size_t from = 0;
    std::size_t to = 0;
    Pose2d measurement;
    Eigen::Matrix3d information = Eigen::Matrix3d::Identity();
    bool loop_closure = false;
};

struct OptimizationResult
{
    bool converged = false;
    std::size_t iterations = 0;
    double initial_cost = 0.0;
    double final_cost = 0.0;
    double maximum_update = 0.0;
};

double normalizeAngle(double angle);
Pose2d relativePose(const Pose2d &from, const Pose2d &to);

class PoseGraph2d
{
public:
    std::size_t addPose(const Pose2d &pose);
    void addConstraint(const PoseConstraint &constraint);

    const std::vector<Pose2d> &poses() const;
    const std::vector<PoseConstraint> &constraints() const;

    OptimizationResult optimize(
        std::size_t maximum_iterations = 30,
        double update_tolerance = 1.0e-6,
        double huber_delta = 2.0);

private:
    void requireConnected() const;
    double cost(double huber_delta) const;

    std::vector<Pose2d> poses_;
    std::vector<PoseConstraint> constraints_;
};

}  // namespace duojin_l1w_loop_closure
