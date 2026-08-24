#include "duojin_l1w_localization/transform_math.hpp"

#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <diagnostic_msgs/msg/diagnostic_status.hpp>
#include <diagnostic_msgs/msg/key_value.hpp>
#include <geometry_msgs/msg/transform_stamped.hpp>
#include <localization/msg/scan_matching_status.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <rclcpp/rclcpp.hpp>
#include <robots_dog_msgs/msg/localization.hpp>
#include <tf2_geometry_msgs/tf2_geometry_msgs.hpp>
#include <tf2_ros/buffer.h>
#include <tf2_ros/transform_broadcaster.h>
#include <tf2_ros/transform_listener.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

namespace
{

std::string normalizedFrame(std::string frame)
{
    while (!frame.empty() && frame.front() == '/')
        frame.erase(frame.begin());
    return frame;
}

}  // namespace

class MapOdomCorrector final : public rclcpp::Node
{
public:
    MapOdomCorrector()
        : Node("map_odom_corrector")
    {
        m_mapFrame = normalizedFrame(declare_parameter<std::string>("map_frame", "map"));
        m_odomFrame = normalizedFrame(declare_parameter<std::string>("odom_frame", "odom"));
        m_baseFrame = normalizedFrame(declare_parameter<std::string>("base_frame", "base_link"));
        const auto odometryTopic =
            declare_parameter<std::string>("localization_odom_topic",
                                           "/odom/localization_odom");
        const auto statusTopic =
            declare_parameter<std::string>("localization_status_topic",
                                           "/localization_info");
        const auto matchingStatusTopic =
            declare_parameter<std::string>(
                "scan_matching_status_topic",
                "/localization/scan_matching_status");
        m_statusTimeout = declare_parameter<double>("localization_status_timeout", 0.5);
        m_matchingStatusTimeout =
            declare_parameter<double>("scan_matching_status_timeout", 0.5);
        m_transformTimeout = declare_parameter<double>("transform_timeout", 0.1);
        m_maxMatchingError = declare_parameter<double>("max_matching_error", 0.35);
        m_minInlierFraction =
            declare_parameter<double>("min_inlier_fraction", 0.55);
        m_maxTranslationJump =
            declare_parameter<double>("max_correction_translation_jump", 0.75);
        m_maxRotationJump =
            declare_parameter<double>("max_correction_rotation_jump", 0.35);
        m_smoothingAlpha =
            declare_parameter<double>("correction_smoothing_alpha", 0.20);

        if (m_mapFrame.empty() || m_odomFrame.empty() || m_baseFrame.empty())
            throw std::invalid_argument("map, odom and base frame names cannot be empty");
        if (m_statusTimeout <= 0.0 || m_matchingStatusTimeout <= 0.0
            || m_transformTimeout <= 0.0)
            throw std::invalid_argument("timeouts must be positive");
        if (m_maxMatchingError <= 0.0 || m_minInlierFraction < 0.0
            || m_minInlierFraction > 1.0 || m_maxTranslationJump <= 0.0
            || m_maxRotationJump <= 0.0 || m_smoothingAlpha <= 0.0
            || m_smoothingAlpha > 1.0) {
            throw std::invalid_argument("localization quality parameters are invalid");
        }

        m_tfBuffer = std::make_unique<tf2_ros::Buffer>(get_clock());
        m_tfListener = std::make_unique<tf2_ros::TransformListener>(*m_tfBuffer);
        m_tfBroadcaster = std::make_unique<tf2_ros::TransformBroadcaster>(*this);

        m_statusSubscription =
            create_subscription<robots_dog_msgs::msg::Localization>(
                statusTopic,
                rclcpp::QoS(10).reliable(),
                [this](robots_dog_msgs::msg::Localization::ConstSharedPtr message) {
                    if (message->status == 2 && m_lastLocalizationStatus != 2)
                        m_resetCorrection = true;
                    m_localizationHealthy = message->status == 2 || message->status == 3;
                    m_lastStatusReceipt = now();
                    m_lastLocalizationStatus = message->status;
                });
        m_matchingStatusSubscription =
            create_subscription<localization::msg::ScanMatchingStatus>(
                matchingStatusTopic,
                rclcpp::QoS(10).reliable(),
                [this](localization::msg::ScanMatchingStatus::ConstSharedPtr message) {
                    m_lastMatchingError = message->matching_error;
                    m_lastInlierFraction = message->inlier_fraction;
                    m_matchingHealthy =
                        message->has_converged
                        && std::isfinite(m_lastMatchingError)
                        && std::isfinite(m_lastInlierFraction)
                        && m_lastMatchingError <= m_maxMatchingError
                        && m_lastInlierFraction >= m_minInlierFraction;
                    m_lastMatchingReceipt = now();
                });
        m_odometrySubscription =
            create_subscription<nav_msgs::msg::Odometry>(
                odometryTopic,
                rclcpp::QoS(10).reliable(),
                [this](nav_msgs::msg::Odometry::ConstSharedPtr message) {
                    handleLocalization(*message);
                });
        m_diagnosticsPublisher =
            create_publisher<diagnostic_msgs::msg::DiagnosticArray>(
                "/diagnostics", rclcpp::QoS(10).reliable());
        m_diagnosticsTimer = create_wall_timer(
            std::chrono::seconds(1), [this] { publishDiagnostics(); });

        RCLCPP_INFO(get_logger(),
                    "map_odom_corrector: %s -> %s -> %s",
                    m_mapFrame.c_str(), m_odomFrame.c_str(), m_baseFrame.c_str());
    }

private:
    bool statusIsFresh(const rclcpp::Time &current) const
    {
        return m_lastStatusReceipt.nanoseconds() > 0
               && (current - m_lastStatusReceipt).seconds() <= m_statusTimeout;
    }

    bool matchingStatusIsFresh(const rclcpp::Time &current) const
    {
        return m_lastMatchingReceipt.nanoseconds() > 0
               && (current - m_lastMatchingReceipt).seconds()
                      <= m_matchingStatusTimeout;
    }

    void handleLocalization(const nav_msgs::msg::Odometry &message)
    {
        const rclcpp::Time current = now();
        if (!m_localizationHealthy || !statusIsFresh(current)) {
            m_lastError = "localization status is not healthy or fresh";
            return;
        }
        if (!m_matchingHealthy || !matchingStatusIsFresh(current)) {
            m_lastError = "scan match is not converged, fresh, or within quality limits";
            return;
        }
        if (normalizedFrame(message.header.frame_id) != m_mapFrame
            || normalizedFrame(message.child_frame_id) != m_baseFrame) {
            m_lastError = "localization odometry frame contract mismatch";
            return;
        }

        const rclcpp::Time stamp(message.header.stamp);
        try {
            const auto odomToBaseMessage =
                m_tfBuffer->lookupTransform(
                    m_odomFrame,
                    m_baseFrame,
                    stamp,
                    rclcpp::Duration::from_seconds(m_transformTimeout));

            tf2::Transform mapToBase;
            tf2::fromMsg(message.pose.pose, mapToBase);
            tf2::Transform odomToBase;
            tf2::fromMsg(odomToBaseMessage.transform, odomToBase);
            const tf2::Transform measuredMapToOdom =
                duojin_l1w_localization::mapToOdom(mapToBase, odomToBase);
            if (!duojin_l1w_localization::isValidTransform(measuredMapToOdom)) {
                m_lastError = "localization produced an invalid transform";
                return;
            }

            if (!m_hasCorrection || m_resetCorrection) {
                m_filteredMapToOdom = measuredMapToOdom;
                m_hasCorrection = true;
                m_resetCorrection = false;
                m_lastTranslationJump = 0.0;
                m_lastRotationJump = 0.0;
            } else {
                m_lastTranslationJump =
                    duojin_l1w_localization::translationDistance(
                        m_filteredMapToOdom, measuredMapToOdom);
                m_lastRotationJump =
                    duojin_l1w_localization::rotationDistance(
                        m_filteredMapToOdom, measuredMapToOdom);
                if (m_lastTranslationJump > m_maxTranslationJump
                    || m_lastRotationJump > m_maxRotationJump) {
                    ++m_rejectedCorrections;
                    m_lastError = "tracking correction exceeded jump limits";
                    RCLCPP_WARN_THROTTLE(
                        get_logger(), *get_clock(), 2000,
                        "Rejected map -> odom jump: translation %.3f m, rotation %.3f rad",
                        m_lastTranslationJump, m_lastRotationJump);
                    return;
                }
                m_filteredMapToOdom =
                    duojin_l1w_localization::interpolateTransform(
                        m_filteredMapToOdom, measuredMapToOdom, m_smoothingAlpha);
            }

            geometry_msgs::msg::TransformStamped output;
            output.header.stamp = message.header.stamp;
            output.header.frame_id = m_mapFrame;
            output.child_frame_id = m_odomFrame;
            output.transform = tf2::toMsg(m_filteredMapToOdom);
            m_tfBroadcaster->sendTransform(output);
            m_lastCorrectionReceipt = current;
            ++m_acceptedCorrections;
            m_lastError.clear();
        } catch (const tf2::TransformException &error) {
            m_lastError = error.what();
            RCLCPP_WARN_THROTTLE(
                get_logger(), *get_clock(), 2000,
                "Cannot calculate map -> odom: %s", error.what());
        }
    }

    void publishDiagnostics()
    {
        diagnostic_msgs::msg::DiagnosticArray array;
        const rclcpp::Time current = now();
        array.header.stamp = current;
        diagnostic_msgs::msg::DiagnosticStatus status;
        status.name = "l1w/localization/map_odom";
        status.hardware_id = "duojin_l1w";

        const bool statusFresh = statusIsFresh(current);
        const bool matchingFresh = matchingStatusIsFresh(current);
        const bool correctionFresh =
            m_lastCorrectionReceipt.nanoseconds() > 0
            && (current - m_lastCorrectionReceipt).seconds() <= m_statusTimeout;
        if (m_localizationHealthy && statusFresh && m_matchingHealthy
            && matchingFresh && correctionFresh) {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::OK;
            status.message = "quality-gated map -> odom correction active";
        } else {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::ERROR;
            status.message = m_lastError.empty()
                                 ? "map -> odom correction unavailable"
                                 : m_lastError;
        }
        diagnostic_msgs::msg::KeyValue localizationStatus;
        localizationStatus.key = "localization_status";
        localizationStatus.value = std::to_string(m_lastLocalizationStatus);
        status.values.push_back(localizationStatus);
        diagnostic_msgs::msg::KeyValue matchingError;
        matchingError.key = "matching_error";
        matchingError.value = std::to_string(m_lastMatchingError);
        status.values.push_back(matchingError);
        diagnostic_msgs::msg::KeyValue inlierFraction;
        inlierFraction.key = "inlier_fraction";
        inlierFraction.value = std::to_string(m_lastInlierFraction);
        status.values.push_back(inlierFraction);
        diagnostic_msgs::msg::KeyValue translationJump;
        translationJump.key = "correction_translation_jump_m";
        translationJump.value = std::to_string(m_lastTranslationJump);
        status.values.push_back(translationJump);
        diagnostic_msgs::msg::KeyValue rotationJump;
        rotationJump.key = "correction_rotation_jump_rad";
        rotationJump.value = std::to_string(m_lastRotationJump);
        status.values.push_back(rotationJump);
        diagnostic_msgs::msg::KeyValue acceptedCorrections;
        acceptedCorrections.key = "accepted_corrections";
        acceptedCorrections.value = std::to_string(m_acceptedCorrections);
        status.values.push_back(acceptedCorrections);
        diagnostic_msgs::msg::KeyValue rejectedCorrections;
        rejectedCorrections.key = "rejected_corrections";
        rejectedCorrections.value = std::to_string(m_rejectedCorrections);
        status.values.push_back(rejectedCorrections);
        array.status.push_back(status);
        m_diagnosticsPublisher->publish(array);
    }

    std::string m_mapFrame;
    std::string m_odomFrame;
    std::string m_baseFrame;
    double m_statusTimeout = 0.5;
    double m_matchingStatusTimeout = 0.5;
    double m_transformTimeout = 0.1;
    double m_maxMatchingError = 0.35;
    double m_minInlierFraction = 0.55;
    double m_maxTranslationJump = 0.75;
    double m_maxRotationJump = 0.35;
    double m_smoothingAlpha = 0.20;
    bool m_localizationHealthy = false;
    bool m_matchingHealthy = false;
    bool m_hasCorrection = false;
    bool m_resetCorrection = false;
    std::uint8_t m_lastLocalizationStatus = 0;
    double m_lastMatchingError = 0.0;
    double m_lastInlierFraction = 0.0;
    double m_lastTranslationJump = 0.0;
    double m_lastRotationJump = 0.0;
    std::uint64_t m_acceptedCorrections = 0;
    std::uint64_t m_rejectedCorrections = 0;
    rclcpp::Time m_lastStatusReceipt{0, 0, RCL_ROS_TIME};
    rclcpp::Time m_lastMatchingReceipt{0, 0, RCL_ROS_TIME};
    rclcpp::Time m_lastCorrectionReceipt{0, 0, RCL_ROS_TIME};
    tf2::Transform m_filteredMapToOdom = tf2::Transform::getIdentity();
    std::string m_lastError;

    std::unique_ptr<tf2_ros::Buffer> m_tfBuffer;
    std::unique_ptr<tf2_ros::TransformListener> m_tfListener;
    std::unique_ptr<tf2_ros::TransformBroadcaster> m_tfBroadcaster;
    rclcpp::Subscription<robots_dog_msgs::msg::Localization>::SharedPtr
        m_statusSubscription;
    rclcpp::Subscription<localization::msg::ScanMatchingStatus>::SharedPtr
        m_matchingStatusSubscription;
    rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr
        m_odometrySubscription;
    rclcpp::Publisher<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr
        m_diagnosticsPublisher;
    rclcpp::TimerBase::SharedPtr m_diagnosticsTimer;
};

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    try {
        rclcpp::spin(std::make_shared<MapOdomCorrector>());
    } catch (const std::exception &error) {
        RCLCPP_FATAL(rclcpp::get_logger("map_odom_corrector"), "%s", error.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}
