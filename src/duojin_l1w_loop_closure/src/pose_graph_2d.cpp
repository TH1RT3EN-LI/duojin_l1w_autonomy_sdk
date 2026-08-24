#include "duojin_l1w_loop_closure/pose_graph_2d.hpp"

#include <Eigen/Eigenvalues>
#include <Eigen/Sparse>
#include <Eigen/SparseCholesky>

#include <algorithm>
#include <cmath>
#include <queue>
#include <stdexcept>
#include <utility>

namespace duojin_l1w_loop_closure
{
namespace
{

using Matrix3 = Eigen::Matrix3d;
using Vector3 = Eigen::Vector3d;
constexpr double pi = 3.14159265358979323846;

bool finitePose(const Pose2d &pose)
{
    return std::isfinite(pose.x)
           && std::isfinite(pose.y)
           && std::isfinite(pose.yaw);
}

Vector3 errorAndJacobians(
    const Pose2d &from,
    const Pose2d &to,
    const Pose2d &measurement,
    Matrix3 *from_jacobian,
    Matrix3 *to_jacobian)
{
    const double cosine = std::cos(from.yaw);
    const double sine = std::sin(from.yaw);
    const Eigen::Matrix2d rotation_transpose{
        {cosine, sine},
        {-sine, cosine},
    };
    const Eigen::Matrix2d rotation_derivative{
        {-sine, cosine},
        {-cosine, -sine},
    };
    const Eigen::Vector2d difference{to.x - from.x, to.y - from.y};
    const Eigen::Vector2d predicted = rotation_transpose * difference;

    const double measurement_cosine = std::cos(measurement.yaw);
    const double measurement_sine = std::sin(measurement.yaw);
    const Eigen::Matrix2d measurement_rotation_transpose{
        {measurement_cosine, measurement_sine},
        {-measurement_sine, measurement_cosine},
    };

    Vector3 error;
    error.head<2>() = measurement_rotation_transpose
        * (predicted
           - Eigen::Vector2d(measurement.x, measurement.y));
    error.z() = normalizeAngle(
        to.yaw - from.yaw - measurement.yaw);

    if (from_jacobian)
    {
        from_jacobian->setZero();
        from_jacobian->block<2, 2>(0, 0) =
            -measurement_rotation_transpose * rotation_transpose;
        from_jacobian->block<2, 1>(0, 2) =
            measurement_rotation_transpose
            * rotation_derivative * difference;
        (*from_jacobian)(2, 2) = -1.0;
    }
    if (to_jacobian)
    {
        to_jacobian->setZero();
        to_jacobian->block<2, 2>(0, 0) =
            measurement_rotation_transpose * rotation_transpose;
        (*to_jacobian)(2, 2) = 1.0;
    }
    return error;
}

double robustWeight(
    const PoseConstraint &constraint,
    const Vector3 &error,
    double huber_delta)
{
    if (!constraint.loop_closure)
        return 1.0;
    const double magnitude =
        std::sqrt(std::max(0.0, error.dot(constraint.information * error)));
    if (magnitude <= huber_delta || magnitude <= 1.0e-12)
        return 1.0;
    return huber_delta / magnitude;
}

void addBlock(
    std::vector<Eigen::Triplet<double>> *triplets,
    Eigen::Index row,
    Eigen::Index column,
    const Matrix3 &block)
{
    for (Eigen::Index block_row = 0; block_row < 3; ++block_row)
    {
        for (Eigen::Index block_column = 0; block_column < 3; ++block_column)
        {
            triplets->emplace_back(
                row + block_row,
                column + block_column,
                block(block_row, block_column));
        }
    }
}

}  // namespace

double normalizeAngle(double angle)
{
    if (!std::isfinite(angle))
        throw std::invalid_argument("angle must be finite");
    return std::remainder(angle, 2.0 * pi);
}

Pose2d relativePose(const Pose2d &from, const Pose2d &to)
{
    if (!finitePose(from) || !finitePose(to))
        throw std::invalid_argument("poses must be finite");
    const double cosine = std::cos(from.yaw);
    const double sine = std::sin(from.yaw);
    const double dx = to.x - from.x;
    const double dy = to.y - from.y;
    return {
        cosine * dx + sine * dy,
        -sine * dx + cosine * dy,
        normalizeAngle(to.yaw - from.yaw),
    };
}

std::size_t PoseGraph2d::addPose(const Pose2d &pose)
{
    if (!finitePose(pose))
        throw std::invalid_argument("pose must be finite");
    Pose2d normalized = pose;
    normalized.yaw = normalizeAngle(normalized.yaw);
    poses_.push_back(normalized);
    return poses_.size() - 1;
}

void PoseGraph2d::addConstraint(const PoseConstraint &constraint)
{
    if (constraint.from >= poses_.size()
        || constraint.to >= poses_.size()
        || constraint.from == constraint.to)
    {
        throw std::invalid_argument("constraint references invalid poses");
    }
    if (!finitePose(constraint.measurement)
        || !constraint.information.allFinite()
        || !constraint.information.isApprox(
            constraint.information.transpose(), 1.0e-10))
    {
        throw std::invalid_argument("constraint values must be finite and symmetric");
    }
    const Eigen::SelfAdjointEigenSolver<Matrix3> eigen_solver(
        constraint.information);
    if (eigen_solver.info() != Eigen::Success
        || eigen_solver.eigenvalues().minCoeff() <= 0.0)
    {
        throw std::invalid_argument(
            "constraint information must be positive definite");
    }

    PoseConstraint normalized = constraint;
    normalized.measurement.yaw =
        normalizeAngle(normalized.measurement.yaw);
    constraints_.push_back(std::move(normalized));
}

const std::vector<Pose2d> &PoseGraph2d::poses() const
{
    return poses_;
}

const std::vector<PoseConstraint> &PoseGraph2d::constraints() const
{
    return constraints_;
}

void PoseGraph2d::requireConnected() const
{
    if (poses_.empty())
        throw std::logic_error("pose graph is empty");
    std::vector<std::vector<std::size_t>> adjacency(poses_.size());
    for (const auto &constraint : constraints_)
    {
        adjacency[constraint.from].push_back(constraint.to);
        adjacency[constraint.to].push_back(constraint.from);
    }
    std::vector<bool> visited(poses_.size(), false);
    std::queue<std::size_t> pending;
    pending.push(0);
    visited[0] = true;
    while (!pending.empty())
    {
        const auto current = pending.front();
        pending.pop();
        for (const auto neighbor : adjacency[current])
        {
            if (visited[neighbor])
                continue;
            visited[neighbor] = true;
            pending.push(neighbor);
        }
    }
    if (!std::all_of(visited.begin(), visited.end(), [](bool value) {
            return value;
        }))
    {
        throw std::logic_error("pose graph constraints are disconnected");
    }
}

double PoseGraph2d::cost(double huber_delta) const
{
    double total = 0.0;
    for (const auto &constraint : constraints_)
    {
        const auto error = errorAndJacobians(
            poses_[constraint.from],
            poses_[constraint.to],
            constraint.measurement,
            nullptr,
            nullptr);
        const double squared =
            error.dot(constraint.information * error);
        total += robustWeight(constraint, error, huber_delta) * squared;
    }
    return total;
}

OptimizationResult PoseGraph2d::optimize(
    std::size_t maximum_iterations,
    double update_tolerance,
    double huber_delta)
{
    if (maximum_iterations == 0
        || !std::isfinite(update_tolerance)
        || update_tolerance <= 0.0
        || !std::isfinite(huber_delta)
        || huber_delta <= 0.0)
    {
        throw std::invalid_argument(
            "optimization limits must be finite and positive");
    }
    requireConnected();

    OptimizationResult result;
    result.initial_cost = cost(huber_delta);
    result.final_cost = result.initial_cost;
    if (poses_.size() == 1)
    {
        result.converged = true;
        return result;
    }

    const Eigen::Index variable_count =
        static_cast<Eigen::Index>((poses_.size() - 1) * 3);
    for (std::size_t iteration = 0;
         iteration < maximum_iterations;
         ++iteration)
    {
        std::vector<Eigen::Triplet<double>> triplets;
        triplets.reserve(constraints_.size() * 36 + variable_count);
        Eigen::VectorXd gradient = Eigen::VectorXd::Zero(variable_count);

        for (const auto &constraint : constraints_)
        {
            Matrix3 from_jacobian;
            Matrix3 to_jacobian;
            const auto error = errorAndJacobians(
                poses_[constraint.from],
                poses_[constraint.to],
                constraint.measurement,
                &from_jacobian,
                &to_jacobian);
            const Matrix3 information =
                robustWeight(constraint, error, huber_delta)
                * constraint.information;

            const bool optimize_from = constraint.from != 0;
            const bool optimize_to = constraint.to != 0;
            Eigen::Index from_offset = 0;
            Eigen::Index to_offset = 0;
            if (optimize_from)
            {
                from_offset =
                    static_cast<Eigen::Index>((constraint.from - 1) * 3);
            }
            if (optimize_to)
            {
                to_offset =
                    static_cast<Eigen::Index>((constraint.to - 1) * 3);
            }

            if (optimize_from)
            {
                addBlock(
                    &triplets,
                    from_offset,
                    from_offset,
                    from_jacobian.transpose()
                    * information * from_jacobian);
                gradient.segment<3>(from_offset) +=
                    from_jacobian.transpose() * information * error;
            }
            if (optimize_to)
            {
                addBlock(
                    &triplets,
                    to_offset,
                    to_offset,
                    to_jacobian.transpose()
                    * information * to_jacobian);
                gradient.segment<3>(to_offset) +=
                    to_jacobian.transpose() * information * error;
            }
            if (optimize_from && optimize_to)
            {
                const Matrix3 cross =
                    from_jacobian.transpose() * information * to_jacobian;
                addBlock(&triplets, from_offset, to_offset, cross);
                addBlock(
                    &triplets, to_offset, from_offset, cross.transpose());
            }
        }
        for (Eigen::Index index = 0; index < variable_count; ++index)
            triplets.emplace_back(index, index, 1.0e-9);

        Eigen::SparseMatrix<double> hessian(variable_count, variable_count);
        hessian.setFromTriplets(triplets.begin(), triplets.end());
        Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>> solver;
        solver.compute(hessian);
        if (solver.info() != Eigen::Success)
            throw std::runtime_error("pose graph Hessian factorization failed");
        const Eigen::VectorXd update = solver.solve(-gradient);
        if (solver.info() != Eigen::Success || !update.allFinite())
            throw std::runtime_error("pose graph solve failed");

        result.maximum_update = update.cwiseAbs().maxCoeff();
        for (std::size_t pose_index = 1;
             pose_index < poses_.size();
             ++pose_index)
        {
            const Eigen::Index offset =
                static_cast<Eigen::Index>((pose_index - 1) * 3);
            poses_[pose_index].x += update[offset];
            poses_[pose_index].y += update[offset + 1];
            poses_[pose_index].yaw = normalizeAngle(
                poses_[pose_index].yaw + update[offset + 2]);
        }
        result.iterations = iteration + 1;
        result.final_cost = cost(huber_delta);
        if (result.maximum_update <= update_tolerance)
        {
            result.converged = true;
            break;
        }
    }
    return result;
}

}  // namespace duojin_l1w_loop_closure
