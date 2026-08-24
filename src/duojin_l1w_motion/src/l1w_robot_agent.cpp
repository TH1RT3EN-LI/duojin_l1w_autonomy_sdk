#include "duojin_l1w_motion/state_validation.hpp"

#include <zsl-1w/highlevel.h>

#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <diagnostic_msgs/msg/diagnostic_status.hpp>
#include <geometry_msgs/msg/transform_stamped.hpp>
#include <geometry_msgs/msg/twist.hpp>
#include <nav_msgs/msg/odometry.hpp>
#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/battery_state.hpp>
#include <sensor_msgs/msg/imu.hpp>
#include <sensor_msgs/msg/joint_state.hpp>
#include <std_srvs/srv/trigger.hpp>
#include <tf2_ros/transform_broadcaster.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std::chrono_literals;

namespace
{

double positiveParameter(rclcpp::Node *node,
                         const std::string &name,
                         double defaultValue)
{
    const double value = node->declare_parameter<double>(name, defaultValue);
    if (!std::isfinite(value) || value <= 0.0)
        throw std::invalid_argument(name + " must be finite and positive");
    return value;
}

void setDiagonal(std::array<double, 36> *covariance,
                 double positionVariance,
                 double orientationVariance)
{
    covariance->fill(0.0);
    (*covariance)[0] = positionVariance;
    (*covariance)[7] = positionVariance;
    (*covariance)[14] = positionVariance;
    (*covariance)[21] = orientationVariance;
    (*covariance)[28] = orientationVariance;
    (*covariance)[35] = orientationVariance;
}

void setDiagonal(std::array<double, 9> *covariance, double variance)
{
    covariance->fill(0.0);
    (*covariance)[0] = variance;
    (*covariance)[4] = variance;
    (*covariance)[8] = variance;
}

std::vector<double> orderedJoints(const std::vector<float> &abad,
                                  const std::vector<float> &hip,
                                  const std::vector<float> &knee,
                                  const std::vector<float> &foot)
{
    std::vector<double> result;
    result.reserve(16);
    for (std::size_t leg = 0; leg < 4; ++leg) {
        result.push_back(abad[leg]);
        result.push_back(hip[leg]);
        result.push_back(knee[leg]);
        result.push_back(foot[leg]);
    }
    return result;
}

}  // namespace

class L1wRobotAgent final : public rclcpp::Node
{
public:
    L1wRobotAgent()
        : Node("l1w_robot_agent")
    {
        const auto localIp =
            declare_parameter<std::string>("local_ip", "192.168.20.202");
        const int localPort = declare_parameter<int>("local_port", 43988);
        const auto robotIp =
            declare_parameter<std::string>("robot_ip", "192.168.20.201");
        m_odomFrame = declare_parameter<std::string>("odom_frame", "odom");
        m_baseFrame = declare_parameter<std::string>("base_frame", "base_link");
        m_imuFrame = declare_parameter<std::string>("imu_frame", "base_link");

        const double stateRate =
            positiveParameter(this, "state_publish_rate", 50.0);
        const double commandRate =
            positiveParameter(this, "command_publish_rate", 20.0);
        m_commandTimeout =
            std::chrono::duration<double>(
                positiveParameter(this, "command_timeout", 0.25));
        m_maximumForward =
            positiveParameter(this, "maximum_forward_speed", 0.60);
        m_maximumLateral =
            positiveParameter(this, "maximum_lateral_speed", 0.30);
        m_maximumYawRate =
            positiveParameter(this, "maximum_yaw_rate", 0.80);
        m_maximumForwardAcceleration =
            positiveParameter(this, "maximum_forward_acceleration", 0.80);
        m_maximumLateralAcceleration =
            positiveParameter(this, "maximum_lateral_acceleration", 0.60);
        m_maximumYawAcceleration =
            positiveParameter(this, "maximum_yaw_acceleration", 1.00);
        m_commandPeriod = 1.0 / commandRate;

        const double positionStddev =
            positiveParameter(this, "position_stddev", 0.10);
        const double orientationStddev =
            positiveParameter(this, "orientation_stddev", 0.10);
        const double linearVelocityStddev =
            positiveParameter(this, "linear_velocity_stddev", 0.20);
        const double angularVelocityStddev =
            positiveParameter(this, "angular_velocity_stddev", 0.20);
        const double imuOrientationStddev =
            positiveParameter(this, "imu_orientation_stddev", 0.10);
        const double imuAngularVelocityStddev =
            positiveParameter(this, "imu_angular_velocity_stddev", 0.05);
        const double imuLinearAccelerationStddev =
            positiveParameter(this, "imu_linear_acceleration_stddev", 0.20);

        if (localPort <= 0 || localPort > 65535)
            throw std::invalid_argument("local_port must be between 1 and 65535");
        if (localIp.empty() || robotIp.empty() || m_odomFrame.empty()
            || m_baseFrame.empty() || m_imuFrame.empty()) {
            throw std::invalid_argument("network addresses and frames cannot be empty");
        }

        setDiagonal(&m_poseCovariance,
                    positionStddev * positionStddev,
                    orientationStddev * orientationStddev);
        setDiagonal(&m_twistCovariance,
                    linearVelocityStddev * linearVelocityStddev,
                    angularVelocityStddev * angularVelocityStddev);
        setDiagonal(&m_imuOrientationCovariance,
                    imuOrientationStddev * imuOrientationStddev);
        setDiagonal(&m_imuAngularVelocityCovariance,
                    imuAngularVelocityStddev * imuAngularVelocityStddev);
        setDiagonal(&m_imuLinearAccelerationCovariance,
                    imuLinearAccelerationStddev * imuLinearAccelerationStddev);

        m_odometryPublisher =
            create_publisher<nav_msgs::msg::Odometry>(
                "/state/odom", rclcpp::SensorDataQoS());
        m_imuPublisher =
            create_publisher<sensor_msgs::msg::Imu>(
                "/state/imu", rclcpp::SensorDataQoS());
        m_jointPublisher =
            create_publisher<sensor_msgs::msg::JointState>(
                "/joint_states", rclcpp::SensorDataQoS());
        m_batteryPublisher =
            create_publisher<sensor_msgs::msg::BatteryState>(
                "/state/battery", rclcpp::QoS(5).reliable());
        m_diagnosticsPublisher =
            create_publisher<diagnostic_msgs::msg::DiagnosticArray>(
                "/diagnostics", rclcpp::QoS(10).reliable());
        m_tfBroadcaster =
            std::make_unique<tf2_ros::TransformBroadcaster>(*this);

        m_commandSubscription =
            create_subscription<geometry_msgs::msg::Twist>(
                "/motion/cmd_vel_safe",
                rclcpp::QoS(1).reliable(),
                [this](geometry_msgs::msg::Twist::ConstSharedPtr message) {
                    acceptCommand(*message);
                });
        m_standService = create_service<std_srvs::srv::Trigger>(
            "/robot/stand",
            [this](const std_srvs::srv::Trigger::Request::SharedPtr,
                   std_srvs::srv::Trigger::Response::SharedPtr response) {
                runAction("stand", [this] { return m_sdk->standUp(); }, response);
            });
        m_lieDownService = create_service<std_srvs::srv::Trigger>(
            "/robot/lie_down",
            [this](const std_srvs::srv::Trigger::Request::SharedPtr,
                   std_srvs::srv::Trigger::Response::SharedPtr response) {
                runAction("lie_down", [this] { return m_sdk->lieDown(); }, response);
            });
        m_passiveService = create_service<std_srvs::srv::Trigger>(
            "/robot/passive",
            [this](const std_srvs::srv::Trigger::Request::SharedPtr,
                   std_srvs::srv::Trigger::Response::SharedPtr response) {
                runAction("passive", [this] { return m_sdk->passive(); }, response);
            });

        m_sdk = std::make_unique<mc_sdk::zsl_1w::HighLevel>();
        m_sdk->initRobot(localIp, localPort, robotIp);

        m_stateTimer = create_wall_timer(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::duration<double>(1.0 / stateRate)),
            [this] { publishState(); });
        m_commandTimer = create_wall_timer(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::duration<double>(1.0 / commandRate)),
            [this] { publishCommand(); });
        m_diagnosticsTimer =
            create_wall_timer(1s, [this] { publishDiagnostics(); });

        RCLCPP_INFO(get_logger(),
                    "L1W robot agent owns SDK %s:%d -> %s",
                    localIp.c_str(), localPort, robotIp.c_str());
    }

    ~L1wRobotAgent() override
    {
        if (!m_sdk || !m_commandSeen)
            return;
        for (int attempt = 0; attempt < 3; ++attempt) {
            try {
                m_sdk->move(0.0F, 0.0F, 0.0F);
            } catch (...) {
                break;
            }
        }
    }

private:
    bool stateVectorsAreValid(const std::vector<float> &position,
                              const std::vector<float> &quaternion,
                              const std::vector<float> &bodyVelocity,
                              const std::vector<float> &bodyAcceleration,
                              const std::vector<float> &bodyGyro,
                              std::array<double, 4> *normalized) const
    {
        return duojin_l1w_motion::finiteVector(position, 3)
               && duojin_l1w_motion::normalizedQuaternion(
                   quaternion, normalized)
               && duojin_l1w_motion::finiteVector(bodyVelocity, 3)
               && duojin_l1w_motion::finiteVector(bodyAcceleration, 3)
               && duojin_l1w_motion::finiteVector(bodyGyro, 3);
    }

    void publishState()
    {
        try {
            const bool connected = m_sdk->checkConnect();
            if (!connected) {
                if (m_connected)
                    RCLCPP_ERROR(get_logger(), "L1W SDK state connection lost");
                m_connected = false;
                m_lastError = "SDK state connection is not active";
                return;
            }

            const auto position = m_sdk->getPosition();
            const auto quaternion = m_sdk->getQuaternion();
            const auto bodyVelocity = m_sdk->getBodyVelocity();
            const auto bodyAcceleration = m_sdk->getBodyAcc();
            const auto bodyGyro = m_sdk->getBodyGyro();
            std::array<double, 4> orientation{};
            if (!stateVectorsAreValid(position,
                                      quaternion,
                                      bodyVelocity,
                                      bodyAcceleration,
                                      bodyGyro,
                                      &orientation)) {
                m_lastError = "SDK returned invalid or non-finite state";
                return;
            }

            const auto stamp = now();
            nav_msgs::msg::Odometry odometry;
            odometry.header.stamp = stamp;
            odometry.header.frame_id = m_odomFrame;
            odometry.child_frame_id = m_baseFrame;
            odometry.pose.pose.position.x = position[0];
            odometry.pose.pose.position.y = position[1];
            odometry.pose.pose.position.z = position[2];
            odometry.pose.pose.orientation.w = orientation[0];
            odometry.pose.pose.orientation.x = orientation[1];
            odometry.pose.pose.orientation.y = orientation[2];
            odometry.pose.pose.orientation.z = orientation[3];
            odometry.pose.covariance = m_poseCovariance;
            odometry.twist.twist.linear.x = bodyVelocity[0];
            odometry.twist.twist.linear.y = bodyVelocity[1];
            odometry.twist.twist.linear.z = bodyVelocity[2];
            odometry.twist.twist.angular.x = bodyGyro[0];
            odometry.twist.twist.angular.y = bodyGyro[1];
            odometry.twist.twist.angular.z = bodyGyro[2];
            odometry.twist.covariance = m_twistCovariance;
            m_odometryPublisher->publish(odometry);

            geometry_msgs::msg::TransformStamped transform;
            transform.header = odometry.header;
            transform.child_frame_id = m_baseFrame;
            transform.transform.translation.x = position[0];
            transform.transform.translation.y = position[1];
            transform.transform.translation.z = position[2];
            transform.transform.rotation = odometry.pose.pose.orientation;
            m_tfBroadcaster->sendTransform(transform);

            sensor_msgs::msg::Imu imu;
            imu.header.stamp = stamp;
            imu.header.frame_id = m_imuFrame;
            imu.orientation = odometry.pose.pose.orientation;
            imu.orientation_covariance = m_imuOrientationCovariance;
            imu.angular_velocity.x = bodyGyro[0];
            imu.angular_velocity.y = bodyGyro[1];
            imu.angular_velocity.z = bodyGyro[2];
            imu.angular_velocity_covariance = m_imuAngularVelocityCovariance;
            imu.linear_acceleration.x = bodyAcceleration[0];
            imu.linear_acceleration.y = bodyAcceleration[1];
            imu.linear_acceleration.z = bodyAcceleration[2];
            imu.linear_acceleration_covariance =
                m_imuLinearAccelerationCovariance;
            m_imuPublisher->publish(imu);

            if (!publishJointState(stamp))
                return;
            publishBattery(stamp);
            m_connected = true;
            m_lastStateReceipt = std::chrono::steady_clock::now();
            m_lastError.clear();
        } catch (const std::exception &error) {
            m_connected = false;
            m_lastError = error.what();
            RCLCPP_ERROR_THROTTLE(
                get_logger(), *get_clock(), 2000,
                "Cannot read L1W state: %s", error.what());
        } catch (...) {
            m_connected = false;
            m_lastError = "unknown SDK state error";
        }
    }

    bool publishJointState(const rclcpp::Time &stamp)
    {
        const auto abad = m_sdk->getLegAbadJoint();
        const auto hip = m_sdk->getLegHipJoint();
        const auto knee = m_sdk->getLegKneeJoint();
        const auto foot = m_sdk->getLegFootJoint();
        const auto abadVelocity = m_sdk->getLegAbadJointVel();
        const auto hipVelocity = m_sdk->getLegHipJointVel();
        const auto kneeVelocity = m_sdk->getLegKneeJointVel();
        const auto footVelocity = m_sdk->getLegFootJointVel();
        const auto abadTorque = m_sdk->getLegAbadJointTorque();
        const auto hipTorque = m_sdk->getLegHipJointTorque();
        const auto kneeTorque = m_sdk->getLegKneeJointTorque();
        const auto footTorque = m_sdk->getLegFootJointTorque();
        const std::array<const std::vector<float> *, 12> values{
            &abad, &hip, &knee, &foot,
            &abadVelocity, &hipVelocity, &kneeVelocity, &footVelocity,
            &abadTorque, &hipTorque, &kneeTorque, &footTorque,
        };
        if (!std::all_of(values.begin(), values.end(), [](const auto *value) {
                return duojin_l1w_motion::finiteVector(*value, 4);
            })) {
            m_lastError = "SDK returned invalid joint state";
            return false;
        }

        static const std::vector<std::string> names{
            "FAR_ABAD_JOINT", "FAR_HIP_JOINT", "FAR_KNEE_JOINT", "FAR_FOOT_JOINT",
            "FBL_ABAD_JOINT", "FBL_HIP_JOINT", "FBL_KNEE_JOINT", "FBL_FOOT_JOINT",
            "RAR_ABAD_JOINT", "RAR_HIP_JOINT", "RAR_KNEE_JOINT", "RAR_FOOT_JOINT",
            "RBL_ABAD_JOINT", "RBL_HIP_JOINT", "RBL_KNEE_JOINT", "RBL_FOOT_JOINT",
        };
        sensor_msgs::msg::JointState joints;
        joints.header.stamp = stamp;
        joints.name = names;
        joints.position = orderedJoints(abad, hip, knee, foot);
        joints.velocity = orderedJoints(
            abadVelocity, hipVelocity, kneeVelocity, footVelocity);
        joints.effort = orderedJoints(
            abadTorque, hipTorque, kneeTorque, footTorque);
        m_jointPublisher->publish(joints);
        return true;
    }

    void publishBattery(const rclcpp::Time &stamp)
    {
        sensor_msgs::msg::BatteryState battery;
        battery.header.stamp = stamp;
        battery.percentage =
            std::clamp(static_cast<double>(m_sdk->getBatteryPower()) / 100.0,
                       0.0,
                       1.0);
        battery.power_supply_status =
            sensor_msgs::msg::BatteryState::POWER_SUPPLY_STATUS_UNKNOWN;
        battery.power_supply_health =
            sensor_msgs::msg::BatteryState::POWER_SUPPLY_HEALTH_UNKNOWN;
        battery.power_supply_technology =
            sensor_msgs::msg::BatteryState::POWER_SUPPLY_TECHNOLOGY_UNKNOWN;
        battery.present = true;
        m_batteryPublisher->publish(battery);
    }

    void acceptCommand(const geometry_msgs::msg::Twist &message)
    {
        duojin_l1w_motion::Command command{
            message.linear.x,
            message.linear.y,
            message.angular.z,
        };
        if (!duojin_l1w_motion::finiteCommand(command)) {
            m_lastError = "rejected non-finite motion command";
            return;
        }
        m_command = duojin_l1w_motion::clampCommand(
            command, m_maximumForward, m_maximumLateral, m_maximumYawRate);
        m_lastCommandReceipt = std::chrono::steady_clock::now();
        m_commandSeen = true;
    }

    void publishCommand()
    {
        if (!m_sdk || !m_connected || !m_commandSeen) {
            if (!m_connected)
                m_sentCommand = {};
            return;
        }
        const bool fresh =
            std::chrono::steady_clock::now() - m_lastCommandReceipt
            <= m_commandTimeout;
        const auto target =
            fresh ? m_command : duojin_l1w_motion::Command{};
        const auto command = duojin_l1w_motion::limitCommandIncrease(
            m_sentCommand,
            target,
            m_maximumForwardAcceleration,
            m_maximumLateralAcceleration,
            m_maximumYawAcceleration,
            m_commandPeriod);
        try {
            const std::uint32_t result =
                m_sdk->move(static_cast<float>(command.forward),
                            static_cast<float>(command.lateral),
                            static_cast<float>(command.yawRate));
            if (result == 0) {
                m_sentCommand = command;
            } else {
                m_lastError = "SDK move returned error " + std::to_string(result);
            }
        } catch (const std::exception &error) {
            m_lastError = error.what();
        } catch (...) {
            m_lastError = "unknown SDK command error";
        }
    }

    template<typename Action>
    void runAction(const std::string &name,
                   Action action,
                   const std_srvs::srv::Trigger::Response::SharedPtr &response)
    {
        if (!m_sdk || !m_connected) {
            response->success = false;
            response->message = "SDK state connection is not active";
            return;
        }
        try {
            const std::uint32_t result = action();
            response->success = result == 0;
            response->message =
                response->success
                    ? name + " command accepted"
                    : name + " command failed: " + std::to_string(result);
        } catch (const std::exception &error) {
            response->success = false;
            response->message = error.what();
        } catch (...) {
            response->success = false;
            response->message = "unknown SDK action error";
        }
    }

    void publishDiagnostics()
    {
        diagnostic_msgs::msg::DiagnosticArray array;
        array.header.stamp = now();
        diagnostic_msgs::msg::DiagnosticStatus status;
        status.name = "l1w/robot_agent";
        status.hardware_id = "duojin_l1w";

        const bool stateFresh =
            m_connected
            && std::chrono::steady_clock::now() - m_lastStateReceipt < 500ms;
        if (stateFresh && m_lastError.empty()) {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::OK;
            status.message = "SDK state and odometry active";
        } else {
            status.level = diagnostic_msgs::msg::DiagnosticStatus::ERROR;
            status.message =
                m_lastError.empty() ? "SDK state stale" : m_lastError;
        }
        array.status.push_back(status);
        m_diagnosticsPublisher->publish(array);
    }

    std::unique_ptr<mc_sdk::zsl_1w::HighLevel> m_sdk;
    std::string m_odomFrame;
    std::string m_baseFrame;
    std::string m_imuFrame;
    double m_maximumForward = 0.60;
    double m_maximumLateral = 0.30;
    double m_maximumYawRate = 0.80;
    double m_maximumForwardAcceleration = 0.80;
    double m_maximumLateralAcceleration = 0.60;
    double m_maximumYawAcceleration = 1.00;
    double m_commandPeriod = 0.05;
    std::chrono::duration<double> m_commandTimeout{0.25};
    bool m_connected = false;
    bool m_commandSeen = false;
    duojin_l1w_motion::Command m_command;
    duojin_l1w_motion::Command m_sentCommand;
    std::chrono::steady_clock::time_point m_lastCommandReceipt{};
    std::chrono::steady_clock::time_point m_lastStateReceipt{};
    std::string m_lastError;

    std::array<double, 36> m_poseCovariance{};
    std::array<double, 36> m_twistCovariance{};
    std::array<double, 9> m_imuOrientationCovariance{};
    std::array<double, 9> m_imuAngularVelocityCovariance{};
    std::array<double, 9> m_imuLinearAccelerationCovariance{};

    rclcpp::Publisher<nav_msgs::msg::Odometry>::SharedPtr m_odometryPublisher;
    rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr m_imuPublisher;
    rclcpp::Publisher<sensor_msgs::msg::JointState>::SharedPtr m_jointPublisher;
    rclcpp::Publisher<sensor_msgs::msg::BatteryState>::SharedPtr m_batteryPublisher;
    rclcpp::Publisher<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr
        m_diagnosticsPublisher;
    std::unique_ptr<tf2_ros::TransformBroadcaster> m_tfBroadcaster;
    rclcpp::Subscription<geometry_msgs::msg::Twist>::SharedPtr
        m_commandSubscription;
    rclcpp::Service<std_srvs::srv::Trigger>::SharedPtr m_standService;
    rclcpp::Service<std_srvs::srv::Trigger>::SharedPtr m_lieDownService;
    rclcpp::Service<std_srvs::srv::Trigger>::SharedPtr m_passiveService;
    rclcpp::TimerBase::SharedPtr m_stateTimer;
    rclcpp::TimerBase::SharedPtr m_commandTimer;
    rclcpp::TimerBase::SharedPtr m_diagnosticsTimer;
};

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    try {
        rclcpp::spin(std::make_shared<L1wRobotAgent>());
    } catch (const std::exception &error) {
        RCLCPP_FATAL(rclcpp::get_logger("l1w_robot_agent"), "%s", error.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}
