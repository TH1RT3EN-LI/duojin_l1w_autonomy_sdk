#include "duojin_l1w_loop_closure/keyframe_policy.hpp"
#include "duojin_l1w_loop_closure/pose_graph_2d.hpp"
#include "pcd2grid.h"

#include <fast_gicp/gicp/fast_gicp.hpp>

#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <diagnostic_msgs/msg/diagnostic_status.hpp>
#include <diagnostic_msgs/msg/key_value.hpp>
#include <geometry_msgs/msg/pose_stamped.hpp>
#include <message_filters/subscriber.h>
#include <message_filters/sync_policies/approximate_time.h>
#include <message_filters/synchronizer.h>
#include <nav_msgs/msg/odometry.hpp>
#include <nav_msgs/msg/path.hpp>
#include <pcl/common/transforms.h>
#include <pcl/filters/voxel_grid.h>
#include <pcl/io/pcd_io.h>
#include <pcl/point_cloud.h>
#include <pcl/point_types.h>
#include <pcl_conversions/pcl_conversions.h>
#include <rclcpp/rclcpp.hpp>
#include <rmw/qos_profiles.h>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <std_srvs/srv/trigger.hpp>

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dlc = duojin_l1w_loop_closure;
using namespace std::chrono_literals;

namespace
{

using Point = pcl::PointXYZ;
using Cloud = pcl::PointCloud<Point>;
using CloudPtr = Cloud::Ptr;
using SyncPolicy = message_filters::sync_policies::ApproximateTime<
    sensor_msgs::msg::PointCloud2,
    nav_msgs::msg::Odometry>;

double positiveParameter(
    rclcpp::Node *node,
    const std::string &name,
    double default_value)
{
    const double value = node->declare_parameter<double>(name, default_value);
    if (!std::isfinite(value) || value <= 0.0)
        throw std::invalid_argument(name + " must be finite and positive");
    return value;
}

std::int64_t positiveIntegerParameter(
    rclcpp::Node *node,
    const std::string &name,
    std::int64_t default_value)
{
    const auto value =
        node->declare_parameter<std::int64_t>(name, default_value);
    if (value <= 0)
        throw std::invalid_argument(name + " must be positive");
    return value;
}

Eigen::Isometry3d odometryPose(const nav_msgs::msg::Odometry &odometry)
{
    const auto &position = odometry.pose.pose.position;
    const auto &orientation = odometry.pose.pose.orientation;
    Eigen::Quaterniond quaternion(
        orientation.w,
        orientation.x,
        orientation.y,
        orientation.z);
    if (!quaternion.coeffs().allFinite()
        || quaternion.squaredNorm() < 1.0e-12
        || !std::isfinite(position.x)
        || !std::isfinite(position.y)
        || !std::isfinite(position.z))
    {
        throw std::invalid_argument("odometry pose is invalid");
    }
    quaternion.normalize();
    Eigen::Isometry3d pose = Eigen::Isometry3d::Identity();
    pose.linear() = quaternion.toRotationMatrix();
    pose.translation() =
        Eigen::Vector3d(position.x, position.y, position.z);
    return pose;
}

dlc::Pose2d planarPose(const Eigen::Isometry3d &pose)
{
    return {
        pose.translation().x(),
        pose.translation().y(),
        std::atan2(pose.linear()(1, 0), pose.linear()(0, 0)),
    };
}

Eigen::Isometry3d planarCorrection(
    const dlc::Pose2d &original,
    const dlc::Pose2d &optimized)
{
    const double delta_yaw =
        dlc::normalizeAngle(optimized.yaw - original.yaw);
    const Eigen::AngleAxisd rotation(
        delta_yaw, Eigen::Vector3d::UnitZ());
    Eigen::Isometry3d correction = Eigen::Isometry3d::Identity();
    correction.linear() = rotation.toRotationMatrix();
    const Eigen::Vector2d rotated_original =
        correction.linear().topLeftCorner<2, 2>()
        * Eigen::Vector2d(original.x, original.y);
    correction.translation().x() = optimized.x - rotated_original.x();
    correction.translation().y() = optimized.y - rotated_original.y();
    return correction;
}

geometry_msgs::msg::Pose eigenPose(const Eigen::Isometry3d &pose)
{
    geometry_msgs::msg::Pose message;
    message.position.x = pose.translation().x();
    message.position.y = pose.translation().y();
    message.position.z = pose.translation().z();
    const Eigen::Quaterniond quaternion(pose.linear());
    message.orientation.w = quaternion.w();
    message.orientation.x = quaternion.x();
    message.orientation.y = quaternion.y();
    message.orientation.z = quaternion.z();
    return message;
}

diagnostic_msgs::msg::KeyValue diagnosticValue(
    const std::string &key,
    const std::string &value)
{
    diagnostic_msgs::msg::KeyValue item;
    item.key = key;
    item.value = value;
    return item;
}

}  // namespace

class LoopClosureNode final : public rclcpp::Node
{
public:
    LoopClosureNode()
        : Node("l1w_loop_closure")
    {
        m_keyframePolicy.minimum_translation =
            positiveParameter(this, "keyframe_translation", 0.50);
        m_keyframePolicy.minimum_rotation =
            positiveParameter(this, "keyframe_rotation", 0.20);
        m_keyframePolicy.minimum_interval =
            positiveParameter(this, "keyframe_minimum_interval", 0.10);
        m_keyframePolicy.maximum_interval =
            positiveParameter(this, "keyframe_maximum_interval", 2.0);
        dlc::validatePolicy(m_keyframePolicy);

        m_candidatePolicy.search_radius =
            positiveParameter(this, "loop_search_radius", 2.0);
        m_candidatePolicy.minimum_path_separation =
            positiveParameter(this, "loop_minimum_path_distance", 8.0);
        m_candidatePolicy.minimum_index_separation =
            static_cast<std::size_t>(positiveIntegerParameter(
                this, "loop_minimum_keyframe_separation", 30));
        m_candidatePolicy.candidate_index_separation =
            static_cast<std::size_t>(positiveIntegerParameter(
                this, "loop_candidate_separation", 10));
        m_candidatePolicy.maximum_candidates =
            static_cast<std::size_t>(positiveIntegerParameter(
                this, "loop_maximum_candidates", 5));
        dlc::validatePolicy(m_candidatePolicy);

        m_keyframeVoxelSize =
            positiveParameter(this, "keyframe_voxel_size", 0.20);
        m_mapVoxelSize =
            positiveParameter(this, "map_voxel_size", 0.10);
        m_maximumCorrespondenceDistance =
            positiveParameter(this, "gicp_maximum_correspondence", 1.0);
        m_maximumFitness =
            positiveParameter(this, "gicp_maximum_fitness", 0.30);
        m_maximumCorrectionTranslation =
            positiveParameter(this, "gicp_maximum_correction_translation", 1.0);
        m_maximumCorrectionYaw =
            positiveParameter(this, "gicp_maximum_correction_yaw", 0.50);
        m_syncTolerance =
            positiveParameter(this, "synchronization_tolerance", 0.05);
        m_minimumCloudPoints =
            static_cast<std::size_t>(positiveIntegerParameter(
                this, "minimum_cloud_points", 500));
        m_gicpThreads = static_cast<int>(positiveIntegerParameter(
            this, "gicp_threads", 4));
        declare_parameter<std::string>("output_pcd", "");
        m_gridOptions.thre_z_min =
            positiveParameter(this, "grid_minimum_height", 0.05);
        m_gridOptions.thre_z_max =
            positiveParameter(this, "grid_maximum_height", 2.0);
        if (m_gridOptions.thre_z_max <= m_gridOptions.thre_z_min)
            throw std::invalid_argument(
                "grid_maximum_height must exceed grid_minimum_height");
        m_gridOptions.flag_pass_through = 0;
        m_gridOptions.map_resolution =
            positiveParameter(this, "grid_resolution", 0.05);
        m_gridOptions.thre_radius =
            positiveParameter(this, "grid_outlier_radius", 0.25);
        m_gridOptions.thres_point_count =
            static_cast<int>(positiveIntegerParameter(
                this, "grid_minimum_neighbors", 3));

        m_cloudSubscriber.subscribe(
            this, "/world_points", rmw_qos_profile_sensor_data);
        m_odometrySubscriber.subscribe(
            this, "/slam_odom", rmw_qos_profile_sensor_data);
        m_synchronizer =
            std::make_shared<message_filters::Synchronizer<SyncPolicy>>(
                SyncPolicy(10), m_cloudSubscriber, m_odometrySubscriber);
        m_synchronizer->setMaxIntervalDuration(
            rclcpp::Duration::from_seconds(m_syncTolerance));
        m_synchronizer->registerCallback(
            std::bind(
                &LoopClosureNode::synchronizedCallback,
                this,
                std::placeholders::_1,
                std::placeholders::_2));

        m_mapPublisher = create_publisher<sensor_msgs::msg::PointCloud2>(
            "/loop_closure/map_points",
            rclcpp::QoS(1).reliable().transient_local());
        m_pathPublisher = create_publisher<nav_msgs::msg::Path>(
            "/loop_closure/path",
            rclcpp::QoS(1).reliable().transient_local());
        m_diagnosticsPublisher =
            create_publisher<diagnostic_msgs::msg::DiagnosticArray>(
                "/diagnostics", rclcpp::QoS(10).reliable());
        m_saveService = create_service<std_srvs::srv::Trigger>(
            "/loop_closure/save_map",
            std::bind(
                &LoopClosureNode::saveMap,
                this,
                std::placeholders::_1,
                std::placeholders::_2));
        m_diagnosticsTimer =
            create_wall_timer(1s, [this] { publishDiagnostics(); });
    }

private:
    struct Keyframe
    {
        dlc::TimedKeyframe metadata;
        Eigen::Isometry3d odometry_pose = Eigen::Isometry3d::Identity();
        CloudPtr cloud;
    };

    struct LoopMeasurement
    {
        std::size_t candidate_index = 0;
        dlc::Pose2d relative_pose;
        double fitness = std::numeric_limits<double>::infinity();
    };

    void synchronizedCallback(
        const sensor_msgs::msg::PointCloud2::ConstSharedPtr &cloud_message,
        const nav_msgs::msg::Odometry::ConstSharedPtr &odometry_message)
    {
        try
        {
            if (cloud_message->header.frame_id.empty()
                || odometry_message->header.frame_id.empty()
                || cloud_message->header.frame_id
                    != odometry_message->header.frame_id)
            {
                throw std::invalid_argument(
                    "world cloud and SLAM odometry frames do not match");
            }
            const Eigen::Isometry3d odometry_pose =
                odometryPose(*odometry_message);
            const dlc::Pose2d pose = planarPose(odometry_pose);
            const double stamp =
                rclcpp::Time(cloud_message->header.stamp).seconds();
            if (!m_keyframes.empty()
                && !dlc::shouldCreateKeyframe(
                    m_keyframes.back().metadata,
                    pose,
                    stamp,
                    m_keyframePolicy))
            {
                return;
            }

            auto world_cloud = CloudPtr(new Cloud());
            pcl::fromROSMsg(*cloud_message, *world_cloud);
            if (world_cloud->size() < m_minimumCloudPoints)
                throw std::runtime_error("world cloud contains too few points");

            auto local_cloud = CloudPtr(new Cloud());
            pcl::transformPointCloud(
                *world_cloud,
                *local_cloud,
                odometry_pose.inverse().matrix().cast<float>());
            pcl::VoxelGrid<Point> voxel_filter;
            voxel_filter.setLeafSize(
                static_cast<float>(m_keyframeVoxelSize),
                static_cast<float>(m_keyframeVoxelSize),
                static_cast<float>(m_keyframeVoxelSize));
            voxel_filter.setInputCloud(local_cloud);
            auto filtered_cloud = CloudPtr(new Cloud());
            voxel_filter.filter(*filtered_cloud);
            if (filtered_cloud->size() < m_minimumCloudPoints)
                throw std::runtime_error(
                    "downsampled keyframe contains too few points");

            double cumulative_distance = 0.0;
            if (!m_keyframes.empty())
            {
                const auto &previous = m_keyframes.back().metadata;
                cumulative_distance =
                    previous.cumulative_distance
                    + std::hypot(
                        pose.x - previous.pose.x,
                        pose.y - previous.pose.y);
            }
            Keyframe keyframe;
            keyframe.metadata = {
                pose, stamp, cumulative_distance};
            keyframe.odometry_pose = odometry_pose;
            keyframe.cloud = std::move(filtered_cloud);
            addKeyframe(std::move(keyframe));
            m_frameId = cloud_message->header.frame_id;
            m_lastError.clear();
        }
        catch (const std::exception &error)
        {
            m_lastError = error.what();
            RCLCPP_WARN_THROTTLE(
                get_logger(),
                *get_clock(),
                2000,
                "Loop closure rejected input: %s",
                error.what());
        }
    }

    void addKeyframe(Keyframe keyframe)
    {
        const std::size_t graph_index =
            m_graph.addPose(keyframe.metadata.pose);
        if (graph_index != m_keyframes.size())
            throw std::logic_error("pose graph and keyframe indices diverged");

        if (!m_keyframes.empty())
        {
            const std::size_t previous_index = m_keyframes.size() - 1;
            const auto measurement = dlc::relativePose(
                m_keyframes.back().metadata.pose,
                keyframe.metadata.pose);
            m_graph.addConstraint({
                previous_index,
                graph_index,
                measurement,
                (Eigen::Vector3d(40.0, 40.0, 80.0)).asDiagonal(),
                false,
            });
        }
        m_keyframes.push_back(std::move(keyframe));

        const auto metadata = metadataView();
        const auto candidates = dlc::findLoopCandidates(
            metadata, graph_index, m_candidatePolicy);
        std::optional<LoopMeasurement> best;
        for (const auto candidate_index : candidates)
        {
            const auto measurement =
                verifyLoop(candidate_index, graph_index);
            if (measurement
                && (!best || measurement->fitness < best->fitness))
            {
                best = measurement;
            }
        }
        if (best)
        {
            const double information_weight = std::clamp(
                1.0 / std::max(best->fitness, 0.02), 5.0, 50.0);
            m_graph.addConstraint({
                best->candidate_index,
                graph_index,
                best->relative_pose,
                (Eigen::Vector3d(
                    information_weight,
                    information_weight,
                    2.0 * information_weight)).asDiagonal(),
                true,
            });
            const auto result = m_graph.optimize();
            m_lastOptimizationConverged = result.converged;
            m_lastFitness = best->fitness;
            ++m_loopClosures;
            publishCorrectedOutputs();
        }
        else
        {
            publishOptimizedPath();
        }
    }

    std::vector<dlc::TimedKeyframe> metadataView() const
    {
        std::vector<dlc::TimedKeyframe> metadata;
        metadata.reserve(m_keyframes.size());
        for (const auto &keyframe : m_keyframes)
            metadata.push_back(keyframe.metadata);
        return metadata;
    }

    std::optional<LoopMeasurement> verifyLoop(
        std::size_t candidate_index,
        std::size_t current_index)
    {
        const auto &candidate = m_keyframes[candidate_index];
        const auto &current = m_keyframes[current_index];
        const Eigen::Isometry3d initial =
            candidate.odometry_pose.inverse() * current.odometry_pose;

        fast_gicp::FastGICP<Point, Point> registration;
        registration.setNumThreads(m_gicpThreads);
        registration.setMaximumIterations(64);
        registration.setMaxCorrespondenceDistance(
            m_maximumCorrespondenceDistance);
        registration.setTransformationEpsilon(1.0e-4);
        registration.setInputTarget(candidate.cloud);
        registration.setInputSource(current.cloud);
        Cloud aligned;
        registration.align(aligned, initial.matrix().cast<float>());
        if (!registration.hasConverged())
            return std::nullopt;

        const double fitness = registration.getFitnessScore(
            m_maximumCorrespondenceDistance);
        if (!std::isfinite(fitness) || fitness > m_maximumFitness)
            return std::nullopt;
        const Eigen::Isometry3d final(
            registration.getFinalTransformation().cast<double>());
        const Eigen::Isometry3d correction = initial.inverse() * final;
        const double correction_translation =
            correction.translation().norm();
        const double correction_yaw = std::abs(std::atan2(
            correction.linear()(1, 0), correction.linear()(0, 0)));
        if (correction_translation > m_maximumCorrectionTranslation
            || correction_yaw > m_maximumCorrectionYaw)
        {
            return std::nullopt;
        }

        return LoopMeasurement{
            candidate_index,
            {
                final.translation().x(),
                final.translation().y(),
                std::atan2(final.linear()(1, 0), final.linear()(0, 0)),
            },
            fitness,
        };
    }

    CloudPtr correctedMap() const
    {
        auto combined = CloudPtr(new Cloud());
        const auto &optimized_poses = m_graph.poses();
        for (std::size_t index = 0; index < m_keyframes.size(); ++index)
        {
            const auto correction = planarCorrection(
                m_keyframes[index].metadata.pose,
                optimized_poses[index]);
            const Eigen::Isometry3d corrected_pose =
                correction * m_keyframes[index].odometry_pose;
            Cloud transformed;
            pcl::transformPointCloud(
                *m_keyframes[index].cloud,
                transformed,
                corrected_pose.matrix().cast<float>());
            *combined += transformed;
        }

        pcl::VoxelGrid<Point> voxel_filter;
        voxel_filter.setLeafSize(
            static_cast<float>(m_mapVoxelSize),
            static_cast<float>(m_mapVoxelSize),
            static_cast<float>(m_mapVoxelSize));
        voxel_filter.setInputCloud(combined);
        auto filtered = CloudPtr(new Cloud());
        voxel_filter.filter(*filtered);
        return filtered;
    }

    void publishCorrectedOutputs()
    {
        const auto map = correctedMap();
        sensor_msgs::msg::PointCloud2 message;
        pcl::toROSMsg(*map, message);
        message.header.stamp = now();
        message.header.frame_id = m_frameId;
        m_mapPublisher->publish(message);
        publishOptimizedPath();
    }

    void publishOptimizedPath()
    {
        if (m_frameId.empty())
            return;
        nav_msgs::msg::Path path;
        path.header.stamp = now();
        path.header.frame_id = m_frameId;
        const auto &optimized_poses = m_graph.poses();
        path.poses.reserve(m_keyframes.size());
        for (std::size_t index = 0; index < m_keyframes.size(); ++index)
        {
            const auto correction = planarCorrection(
                m_keyframes[index].metadata.pose,
                optimized_poses[index]);
            geometry_msgs::msg::PoseStamped pose;
            pose.header = path.header;
            pose.pose = eigenPose(
                correction * m_keyframes[index].odometry_pose);
            path.poses.push_back(std::move(pose));
        }
        m_pathPublisher->publish(path);
    }

    void saveMap(
        const std_srvs::srv::Trigger::Request::SharedPtr,
        const std_srvs::srv::Trigger::Response::SharedPtr response)
    {
        const auto output_pcd =
            get_parameter("output_pcd").as_string();
        if (output_pcd.empty())
        {
            response->success = false;
            response->message = "output_pcd parameter is empty";
            return;
        }
        if (m_keyframes.empty())
        {
            response->success = false;
            response->message = "no keyframes are available";
            return;
        }
        const std::filesystem::path pcd_path(output_pcd);
        if (!pcd_path.is_absolute()
            || pcd_path.extension() != ".pcd"
            || pcd_path.stem().empty()
            || pcd_path.parent_path().empty()
            || !std::filesystem::is_directory(pcd_path.parent_path()))
        {
            response->success = false;
            response->message =
                "output_pcd must be an absolute .pcd path in an existing directory";
            return;
        }
        auto artifact_prefix = pcd_path;
        artifact_prefix.replace_extension();
        const auto pgm_path =
            std::filesystem::path(artifact_prefix.string() + ".pgm");
        const auto yaml_path =
            std::filesystem::path(artifact_prefix.string() + ".yaml");
        std::error_code file_error;
        std::filesystem::remove(pgm_path, file_error);
        if (file_error)
        {
            response->success = false;
            response->message = "cannot remove previous PGM staging artifact";
            return;
        }
        std::filesystem::remove(yaml_path, file_error);
        if (file_error)
        {
            response->success = false;
            response->message = "cannot remove previous YAML staging artifact";
            return;
        }

        const auto map = correctedMap();
        const int result =
            pcl::io::savePCDFileBinaryCompressed(output_pcd, *map);
        if (result != 0)
        {
            response->success = false;
            response->message = "failed to save corrected PCD";
            return;
        }

        auto grid_cloud = robot::slam::CloudPtr(
            new robot::slam::PointCloudType());
        grid_cloud->reserve(map->size());
        for (const auto &point : *map)
        {
            robot::slam::PointType grid_point;
            grid_point.x = point.x;
            grid_point.y = point.y;
            grid_point.z = point.z;
            grid_point.intensity = 0.0F;
            grid_point.normal_x = 0.0F;
            grid_point.normal_y = 0.0F;
            grid_point.normal_z = 0.0F;
            grid_point.curvature = 0.0F;
            grid_cloud->push_back(grid_point);
        }
        grid_cloud->width =
            static_cast<std::uint32_t>(grid_cloud->size());
        grid_cloud->height = 1;
        grid_cloud->is_dense = true;
        robot::slam::Pcd2Grid(m_gridOptions).run(
            grid_cloud, artifact_prefix.string());

        const auto valid_artifact = [](const std::filesystem::path &path) {
            std::error_code error;
            return std::filesystem::is_regular_file(path, error)
                   && !error
                   && std::filesystem::file_size(path, error) > 0
                   && !error;
        };
        response->success =
            valid_artifact(pcd_path)
            && valid_artifact(pgm_path)
            && valid_artifact(yaml_path);
        response->message =
            response->success
            ? "saved corrected PCD and navigation grid with "
              + std::to_string(map->size()) + " points"
            : "corrected PCD saved but navigation grid conversion failed";
    }

    void publishDiagnostics()
    {
        diagnostic_msgs::msg::DiagnosticArray array;
        array.header.stamp = now();
        diagnostic_msgs::msg::DiagnosticStatus status;
        status.name = "l1w/loop_closure";
        status.hardware_id = "duojin_l1w";
        if (!m_lastError.empty())
        {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::WARN;
            status.message = m_lastError;
        }
        else if (m_keyframes.empty())
        {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::WARN;
            status.message = "waiting for synchronized mapping data";
        }
        else
        {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::OK;
            status.message =
                m_loopClosures == 0
                ? "recording keyframes; no verified loop yet"
                : "verified loop closures active";
        }
        status.values.push_back(diagnosticValue(
            "keyframes", std::to_string(m_keyframes.size())));
        status.values.push_back(diagnosticValue(
            "loop_closures", std::to_string(m_loopClosures)));
        status.values.push_back(diagnosticValue(
            "last_fitness", std::to_string(m_lastFitness)));
        status.values.push_back(diagnosticValue(
            "last_optimization_converged",
            m_lastOptimizationConverged ? "true" : "false"));
        array.status.push_back(std::move(status));
        m_diagnosticsPublisher->publish(array);
    }

    dlc::KeyframeSelectionPolicy m_keyframePolicy;
    dlc::LoopCandidatePolicy m_candidatePolicy;
    double m_keyframeVoxelSize = 0.20;
    double m_mapVoxelSize = 0.10;
    double m_maximumCorrespondenceDistance = 1.0;
    double m_maximumFitness = 0.30;
    double m_maximumCorrectionTranslation = 1.0;
    double m_maximumCorrectionYaw = 0.50;
    double m_syncTolerance = 0.05;
    std::size_t m_minimumCloudPoints = 500;
    int m_gicpThreads = 4;
    robot::slam::Pcd2GridOptions m_gridOptions;
    std::string m_frameId;

    dlc::PoseGraph2d m_graph;
    std::vector<Keyframe> m_keyframes;
    std::size_t m_loopClosures = 0;
    double m_lastFitness = std::numeric_limits<double>::infinity();
    bool m_lastOptimizationConverged = false;
    std::string m_lastError;

    message_filters::Subscriber<sensor_msgs::msg::PointCloud2>
        m_cloudSubscriber;
    message_filters::Subscriber<nav_msgs::msg::Odometry>
        m_odometrySubscriber;
    std::shared_ptr<message_filters::Synchronizer<SyncPolicy>>
        m_synchronizer;
    rclcpp::Publisher<sensor_msgs::msg::PointCloud2>::SharedPtr
        m_mapPublisher;
    rclcpp::Publisher<nav_msgs::msg::Path>::SharedPtr m_pathPublisher;
    rclcpp::Publisher<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr
        m_diagnosticsPublisher;
    rclcpp::Service<std_srvs::srv::Trigger>::SharedPtr m_saveService;
    rclcpp::TimerBase::SharedPtr m_diagnosticsTimer;
};

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    try
    {
        rclcpp::spin(std::make_shared<LoopClosureNode>());
    }
    catch (const std::exception &error)
    {
        RCLCPP_FATAL(
            rclcpp::get_logger("l1w_loop_closure"), "%s", error.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}
