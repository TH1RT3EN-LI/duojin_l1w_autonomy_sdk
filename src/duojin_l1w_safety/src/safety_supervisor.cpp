#include "duojin_l1w_safety/safety_logic.hpp"

#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <diagnostic_msgs/msg/diagnostic_status.hpp>
#include <diagnostic_msgs/msg/key_value.hpp>
#include <geometry_msgs/msg/twist.hpp>
#include <localization/msg/scan_matching_status.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <rclcpp/rclcpp.hpp>
#include <robots_dog_msgs/msg/localization.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/laser_scan.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <std_srvs/srv/set_bool.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

using namespace std::chrono_literals;

class SafetySupervisor final : public rclcpp::Node
{
public:
    SafetySupervisor()
        : Node("safety_supervisor")
    {
        m_commandTimeout = positive("command_timeout", 0.25);
        m_scanTimeout = positive("scan_timeout", 0.30);
        m_pointcloudTimeout = positive("pointcloud_timeout", 0.30);
        m_imuTimeout = positive("imu_timeout", 0.10);
        m_odometryTimeout = positive("odometry_timeout", 0.50);
        m_localizationTimeout = positive("localization_timeout", 0.50);
        m_scanMatchingTimeout = positive("scan_matching_timeout", 0.50);
        m_stopDistance = positive("stop_distance", 0.65);
        m_slowDistance = positive("slow_distance", 1.20);
        m_sideStopDistance = positive("side_stop_distance", 0.40);
        m_sideSlowDistance = positive("side_slow_distance", 0.75);
        m_corridorHalfWidth = positive("corridor_half_width", 0.30);
        m_cautiousTilt = positive("cautious_tilt_radians", 0.261799);
        m_stopTilt = positive("stop_tilt_radians", 0.436332);
        m_matchingErrorFullSpeed =
            positive("matching_error_full_speed", 0.20);
        m_matchingErrorStop = positive("matching_error_stop", 0.35);
        m_inlierFractionStop =
            declare_parameter<double>("inlier_fraction_stop", 0.55);
        m_inlierFractionFullSpeed =
            declare_parameter<double>("inlier_fraction_full_speed", 0.75);
        const auto minimumPointcloudPoints =
            declare_parameter<std::int64_t>("minimum_pointcloud_points", 100);
        if (minimumPointcloudPoints <= 0)
            throw std::invalid_argument(
                "minimum_pointcloud_points must be positive");
        m_minimumPointcloudPoints =
            static_cast<std::uint64_t>(minimumPointcloudPoints);
        if (m_slowDistance <= m_stopDistance
            || m_sideSlowDistance <= m_sideStopDistance
            || m_stopTilt <= m_cautiousTilt
            || m_matchingErrorStop <= m_matchingErrorFullSpeed
            || !std::isfinite(m_inlierFractionStop)
            || !std::isfinite(m_inlierFractionFullSpeed)
            || m_inlierFractionStop < 0.0
            || m_inlierFractionFullSpeed > 1.0
            || m_inlierFractionFullSpeed <= m_inlierFractionStop) {
            throw std::invalid_argument("safety thresholds are not ordered");
        }

        m_safeCommandPublisher = create_publisher<geometry_msgs::msg::Twist>(
            "/motion/cmd_vel_safe", rclcpp::QoS(1).reliable());
        m_diagnosticsPublisher =
            create_publisher<diagnostic_msgs::msg::DiagnosticArray>(
                "/diagnostics", rclcpp::QoS(10).reliable());

        m_commandSubscription = create_subscription<geometry_msgs::msg::Twist>(
            "/cmd_vel/nav", rclcpp::QoS(1).reliable(),
            [this](geometry_msgs::msg::Twist::ConstSharedPtr message) {
                m_command = {message->linear.x,
                             message->linear.y,
                             message->angular.z};
                m_commandValid = duojin_l1w_safety::finiteCommand(m_command);
                m_commandReceipt = clockNow();
            });
        m_scanSubscription = create_subscription<sensor_msgs::msg::LaserScan>(
            "/laser_scan", rclcpp::SensorDataQoS(),
            [this](sensor_msgs::msg::LaserScan::ConstSharedPtr message) {
                updateClearance(*message);
                m_scanReceipt = clockNow();
            });
        m_pointcloudSubscription =
            create_subscription<sensor_msgs::msg::PointCloud2>(
                "/front_lidar",
                rclcpp::SensorDataQoS(),
                [this](sensor_msgs::msg::PointCloud2::ConstSharedPtr message) {
                    m_pointcloudPoints =
                        static_cast<std::uint64_t>(message->width)
                        * message->height;
                    m_pointcloudValid =
                        duojin_l1w_safety::validPointCloudLayout(
                            message->width,
                            message->height,
                            message->point_step,
                            message->row_step,
                            message->data.size(),
                            m_minimumPointcloudPoints);
                    m_pointcloudReceipt = clockNow();
                });
        m_imuSubscription = create_subscription<sensor_msgs::msg::Imu>(
            "/state/imu", rclcpp::SensorDataQoS(),
            [this](sensor_msgs::msg::Imu::ConstSharedPtr message) {
                const auto &q = message->orientation;
                const double norm =
                    std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
                m_imuValid = std::isfinite(norm) && norm > 1e-6;
                if (m_imuValid) {
                    m_roll = duojin_l1w_safety::rollFromQuaternion(
                        q.w / norm, q.x / norm, q.y / norm, q.z / norm);
                    m_pitch = duojin_l1w_safety::pitchFromQuaternion(
                        q.w / norm, q.x / norm, q.y / norm, q.z / norm);
                }
                m_imuReceipt = clockNow();
            });
        m_odometrySubscription = create_subscription<nav_msgs::msg::Odometry>(
            "/state/odom", rclcpp::SensorDataQoS(),
            [this](nav_msgs::msg::Odometry::ConstSharedPtr message) {
                const auto &p = message->pose.pose.position;
                m_odometryValid =
                    std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
                m_odometryReceipt = clockNow();
            });
        m_localizationSubscription =
            create_subscription<robots_dog_msgs::msg::Localization>(
                "/localization_info", rclcpp::QoS(10).reliable(),
                [this](robots_dog_msgs::msg::Localization::ConstSharedPtr message) {
                    m_localizationHealthy =
                        message->status == 2 || message->status == 3;
                    m_localizationReceipt = clockNow();
                });
        m_scanMatchingSubscription =
            create_subscription<localization::msg::ScanMatchingStatus>(
                "/localization/scan_matching_status",
                rclcpp::QoS(10).reliable(),
                [this](localization::msg::ScanMatchingStatus::ConstSharedPtr message) {
                    m_matchingError = message->matching_error;
                    m_inlierFraction = message->inlier_fraction;
                    m_scanMatchingValid =
                        message->has_converged
                        && std::isfinite(m_matchingError)
                        && m_matchingError >= 0.0
                        && std::isfinite(m_inlierFraction)
                        && m_inlierFraction >= 0.0
                        && m_inlierFraction <= 1.0;
                    m_scanMatchingReceipt = clockNow();
                });
        m_emergencyService = create_service<std_srvs::srv::SetBool>(
            "/safety/set_emergency_stop",
            [this](std_srvs::srv::SetBool::Request::ConstSharedPtr request,
                   std_srvs::srv::SetBool::Response::SharedPtr response) {
                m_emergencyStop = request->data;
                response->success = true;
                response->message =
                    m_emergencyStop ? "emergency stop active"
                                    : "emergency stop released";
            });

        m_publishTimer = create_wall_timer(50ms, [this] { publishSafeCommand(); });
        m_diagnosticsTimer =
            create_wall_timer(1s, [this] { publishDiagnostics(); });
    }

private:
    using Clock = std::chrono::steady_clock;

    double positive(const std::string &name, double fallback)
    {
        const double value = declare_parameter<double>(name, fallback);
        if (!std::isfinite(value) || value <= 0.0)
            throw std::invalid_argument(name + " must be finite and positive");
        return value;
    }

    static Clock::time_point clockNow()
    {
        return Clock::now();
    }

    bool fresh(const Clock::time_point &receipt, double timeout) const
    {
        return receipt.time_since_epoch().count() != 0
               && std::chrono::duration<double>(clockNow() - receipt).count()
                      <= timeout;
    }

    void updateClearance(const sensor_msgs::msg::LaserScan &scan)
    {
        m_frontClearance = std::numeric_limits<double>::infinity();
        m_rearClearance = std::numeric_limits<double>::infinity();
        m_leftClearance = std::numeric_limits<double>::infinity();
        m_rightClearance = std::numeric_limits<double>::infinity();
        m_turnClearance = std::numeric_limits<double>::infinity();
        m_usableScanBeams = 0;
        m_scanValid = std::isfinite(scan.angle_min)
                      && std::isfinite(scan.angle_increment)
                      && scan.angle_increment > 0.0
                      && std::isfinite(scan.range_min)
                      && std::isfinite(scan.range_max)
                      && scan.range_min >= 0.0
                      && scan.range_max > scan.range_min
                      && !scan.ranges.empty();
        if (!m_scanValid)
            return;

        double angle = scan.angle_min;
        for (const float range : scan.ranges) {
            if (duojin_l1w_safety::usableLaserRange(
                    range, scan.range_min, scan.range_max)) {
                ++m_usableScanBeams;
            }
            if (std::isfinite(range)
                && range >= scan.range_min && range <= scan.range_max) {
                const double x = range * std::cos(angle);
                const double y = range * std::sin(angle);
                if (x > 0.0 && std::abs(y) <= m_corridorHalfWidth)
                    m_frontClearance = std::min(m_frontClearance, x);
                if (x < 0.0 && std::abs(y) <= m_corridorHalfWidth)
                    m_rearClearance = std::min(m_rearClearance, -x);
                if (y > 0.0 && std::abs(x) <= m_corridorHalfWidth)
                    m_leftClearance = std::min(m_leftClearance, y);
                if (y < 0.0 && std::abs(x) <= m_corridorHalfWidth)
                    m_rightClearance = std::min(m_rightClearance, -y);
                m_turnClearance =
                    std::min(m_turnClearance, static_cast<double>(range));
            }
            angle += scan.angle_increment;
        }
        m_scanValid = m_usableScanBeams > 0;
    }

    double obstacleScale() const
    {
        double scale = 1.0;
        if (m_command.forward > 0.0) {
            scale = std::min(
                scale,
                duojin_l1w_safety::clearanceScale(
                    m_frontClearance, m_stopDistance, m_slowDistance));
        } else if (m_command.forward < 0.0) {
            scale = std::min(
                scale,
                duojin_l1w_safety::clearanceScale(
                    m_rearClearance, m_stopDistance, m_slowDistance));
        }
        if (m_command.lateral > 0.0) {
            scale = std::min(
                scale,
                duojin_l1w_safety::clearanceScale(
                    m_leftClearance, m_sideStopDistance, m_sideSlowDistance));
        } else if (m_command.lateral < 0.0) {
            scale = std::min(
                scale,
                duojin_l1w_safety::clearanceScale(
                    m_rightClearance, m_sideStopDistance, m_sideSlowDistance));
        }
        if (std::abs(m_command.yawRate) > 1e-6) {
            scale = std::min(
                scale,
                duojin_l1w_safety::clearanceScale(
                    m_turnClearance, m_sideStopDistance, m_sideSlowDistance));
        }
        return scale;
    }

    double localizationQualityScale() const
    {
        return std::min(
            duojin_l1w_safety::decreasingQualityScale(
                m_matchingError,
                m_matchingErrorFullSpeed,
                m_matchingErrorStop),
            duojin_l1w_safety::increasingQualityScale(
                m_inlierFraction,
                m_inlierFractionStop,
                m_inlierFractionFullSpeed));
    }

    bool inputsHealthy(std::string *reason) const
    {
        if (m_emergencyStop) {
            *reason = "emergency stop active";
            return false;
        }
        if (!m_commandValid || !fresh(m_commandReceipt, m_commandTimeout)) {
            *reason = "command missing, invalid or stale";
            return false;
        }
        if (!m_scanValid || !fresh(m_scanReceipt, m_scanTimeout)) {
            *reason = "laser scan missing, invalid or stale";
            return false;
        }
        if (!m_pointcloudValid
            || !fresh(m_pointcloudReceipt, m_pointcloudTimeout)) {
            *reason = "point cloud missing, malformed, sparse or stale";
            return false;
        }
        if (!m_imuValid || !fresh(m_imuReceipt, m_imuTimeout)) {
            *reason = "IMU missing, invalid or stale";
            return false;
        }
        if (!m_odometryValid || !fresh(m_odometryReceipt, m_odometryTimeout)) {
            *reason = "odometry missing, invalid or stale";
            return false;
        }
        if (!m_localizationHealthy
            || !fresh(m_localizationReceipt, m_localizationTimeout)) {
            *reason = "localization unhealthy or stale";
            return false;
        }
        if (!m_scanMatchingValid
            || !fresh(m_scanMatchingReceipt, m_scanMatchingTimeout)) {
            *reason = "scan matching unconverged, invalid or stale";
            return false;
        }
        if (localizationQualityScale() <= 0.0) {
            *reason = "scan matching quality is below stop threshold";
            return false;
        }
        const double tilt = std::max(std::abs(m_roll), std::abs(m_pitch));
        if (!std::isfinite(tilt) || tilt >= m_stopTilt) {
            *reason = "robot tilt exceeds stop threshold";
            return false;
        }
        return true;
    }

    void publishSafeCommand()
    {
        std::string reason;
        geometry_msgs::msg::Twist output;
        m_lastScale = 0.0;
        m_lastLocalizationScale = 0.0;
        if (inputsHealthy(&reason)) {
            const double tilt = std::max(std::abs(m_roll), std::abs(m_pitch));
            const double tiltScale =
                tilt <= m_cautiousTilt
                    ? 1.0
                    : 1.0
                          - 0.8 * (tilt - m_cautiousTilt)
                                / (m_stopTilt - m_cautiousTilt);
            const double obstacle = obstacleScale();
            m_lastLocalizationScale = localizationQualityScale();
            m_lastScale =
                std::min({obstacle, tiltScale, m_lastLocalizationScale});
            const auto safe = duojin_l1w_safety::scaled(m_command, m_lastScale);
            output.linear.x = safe.forward;
            output.linear.y = safe.lateral;
            output.angular.z = safe.yawRate;
            if (obstacle <= 0.0)
                reason = "obstacle stop zone occupied";
            else if (m_lastLocalizationScale < 0.999)
                reason = "command limited by localization quality";
            else if (tiltScale < 0.999)
                reason = "command limited by robot tilt";
            else
                reason = "command permitted";
        }
        m_lastReason = reason;
        m_safeCommandPublisher->publish(output);
    }

    void publishDiagnostics()
    {
        diagnostic_msgs::msg::DiagnosticArray array;
        array.header.stamp = now();
        diagnostic_msgs::msg::DiagnosticStatus status;
        status.name = "l1w/safety_supervisor";
        status.hardware_id = "duojin_l1w";
        if (m_lastScale <= 0.0)
            status.level = diagnostic_msgs::msg::DiagnosticStatus::ERROR;
        else if (m_lastScale < 0.999)
            status.level = diagnostic_msgs::msg::DiagnosticStatus::WARN;
        else
            status.level = diagnostic_msgs::msg::DiagnosticStatus::OK;
        status.message = m_lastReason;
        diagnostic_msgs::msg::KeyValue outputScale;
        outputScale.key = "output_scale";
        outputScale.value = std::to_string(m_lastScale);
        status.values.push_back(outputScale);
        diagnostic_msgs::msg::KeyValue localizationScale;
        localizationScale.key = "localization_quality_scale";
        localizationScale.value = std::to_string(m_lastLocalizationScale);
        status.values.push_back(localizationScale);
        diagnostic_msgs::msg::KeyValue matchingError;
        matchingError.key = "matching_error";
        matchingError.value = std::to_string(m_matchingError);
        status.values.push_back(matchingError);
        diagnostic_msgs::msg::KeyValue inlierFraction;
        inlierFraction.key = "inlier_fraction";
        inlierFraction.value = std::to_string(m_inlierFraction);
        status.values.push_back(inlierFraction);
        diagnostic_msgs::msg::KeyValue pointcloudPoints;
        pointcloudPoints.key = "pointcloud_points";
        pointcloudPoints.value = std::to_string(m_pointcloudPoints);
        status.values.push_back(pointcloudPoints);
        diagnostic_msgs::msg::KeyValue usableScanBeams;
        usableScanBeams.key = "usable_scan_beams";
        usableScanBeams.value = std::to_string(m_usableScanBeams);
        status.values.push_back(usableScanBeams);
        array.status.push_back(status);
        m_diagnosticsPublisher->publish(array);
    }

    double m_commandTimeout{};
    double m_scanTimeout{};
    double m_pointcloudTimeout{};
    double m_imuTimeout{};
    double m_odometryTimeout{};
    double m_localizationTimeout{};
    double m_scanMatchingTimeout{};
    double m_stopDistance{};
    double m_slowDistance{};
    double m_sideStopDistance{};
    double m_sideSlowDistance{};
    double m_corridorHalfWidth{};
    double m_cautiousTilt{};
    double m_stopTilt{};
    double m_matchingErrorFullSpeed{};
    double m_matchingErrorStop{};
    double m_inlierFractionStop{};
    double m_inlierFractionFullSpeed{};
    std::uint64_t m_minimumPointcloudPoints{};

    duojin_l1w_safety::Command m_command;
    bool m_commandValid = false;
    bool m_scanValid = false;
    bool m_pointcloudValid = false;
    bool m_imuValid = false;
    bool m_odometryValid = false;
    bool m_localizationHealthy = false;
    bool m_scanMatchingValid = false;
    bool m_emergencyStop = true;
    double m_roll = 0.0;
    double m_pitch = 0.0;
    double m_frontClearance = 0.0;
    double m_rearClearance = 0.0;
    double m_leftClearance = 0.0;
    double m_rightClearance = 0.0;
    double m_turnClearance = 0.0;
    double m_lastScale = 0.0;
    double m_lastLocalizationScale = 0.0;
    double m_matchingError = 0.0;
    double m_inlierFraction = 0.0;
    std::uint64_t m_pointcloudPoints = 0;
    std::size_t m_usableScanBeams = 0;
    std::string m_lastReason{"initializing; emergency stop defaults active"};

    Clock::time_point m_commandReceipt{};
    Clock::time_point m_scanReceipt{};
    Clock::time_point m_pointcloudReceipt{};
    Clock::time_point m_imuReceipt{};
    Clock::time_point m_odometryReceipt{};
    Clock::time_point m_localizationReceipt{};
    Clock::time_point m_scanMatchingReceipt{};

    rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr m_safeCommandPublisher;
    rclcpp::Publisher<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr
        m_diagnosticsPublisher;
    rclcpp::Subscription<geometry_msgs::msg::Twist>::SharedPtr
        m_commandSubscription;
    rclcpp::Subscription<sensor_msgs::msg::LaserScan>::SharedPtr
        m_scanSubscription;
    rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr
        m_pointcloudSubscription;
    rclcpp::Subscription<sensor_msgs::msg::Imu>::SharedPtr m_imuSubscription;
    rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr
        m_odometrySubscription;
    rclcpp::Subscription<robots_dog_msgs::msg::Localization>::SharedPtr
        m_localizationSubscription;
    rclcpp::Subscription<localization::msg::ScanMatchingStatus>::SharedPtr
        m_scanMatchingSubscription;
    rclcpp::Service<std_srvs::srv::SetBool>::SharedPtr m_emergencyService;
    rclcpp::TimerBase::SharedPtr m_publishTimer;
    rclcpp::TimerBase::SharedPtr m_diagnosticsTimer;
};

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    try {
        rclcpp::spin(std::make_shared<SafetySupervisor>());
    } catch (const std::exception &error) {
        RCLCPP_FATAL(rclcpp::get_logger("safety_supervisor"), "%s", error.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}
