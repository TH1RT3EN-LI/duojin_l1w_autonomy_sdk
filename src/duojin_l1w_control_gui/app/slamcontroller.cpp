#include "slamcontroller.h"

#include <QDateTime>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QRegularExpression>

#include <nav_msgs/msg/odometry.hpp>
#include <nav_msgs/msg/path.hpp>
#include <rclcpp/rclcpp.hpp>
#include <robots_dog_msgs/srv/load_map.hpp>
#include <robots_dog_msgs/srv/localization_state.hpp>
#include <robots_dog_msgs/srv/map_state.hpp>
#include <sensor_msgs/msg/point_cloud2.hpp>
#include <sensor_msgs/msg/point_field.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

constexpr float kQuick3DUnitsPerMeter = 100.0f;
constexpr float kMapVoxelSizeMeters = 0.12f;
constexpr std::size_t kMaximumCurrentPoints = 60000;
constexpr std::size_t kMaximumMapPoints = 220000;
constexpr std::size_t kMaximumPathPoints = 12000;
constexpr qint64 kMapPublishIntervalMs = 500;
constexpr qint64 kDataTimeoutMs = 3000;

struct Point3f
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct VoxelKey
{
    int x = 0;
    int y = 0;
    int z = 0;

    bool operator==(const VoxelKey &other) const
    {
        return x == other.x && y == other.y && z == other.z;
    }
};

struct VoxelKeyHash
{
    std::size_t operator()(const VoxelKey &key) const noexcept
    {
        const std::size_t h1 = std::hash<int>{}(key.x);
        const std::size_t h2 = std::hash<int>{}(key.y);
        const std::size_t h3 = std::hash<int>{}(key.z);
        return h1 ^ (h2 << 1U) ^ (h3 << 7U);
    }
};

QString shellQuote(QString value)
{
    value.replace(QLatin1Char('\''), QStringLiteral("'\"'\"'"));
    return QLatin1Char('\'') + value + QLatin1Char('\'');
}

template<typename T>
T readNumber(const std::uint8_t *data, bool bigEndian)
{
    std::array<std::uint8_t, sizeof(T)> bytes{};
    std::memcpy(bytes.data(), data, sizeof(T));
#if Q_BYTE_ORDER == Q_LITTLE_ENDIAN
    if (bigEndian)
        std::reverse(bytes.begin(), bytes.end());
#else
    if (!bigEndian)
        std::reverse(bytes.begin(), bytes.end());
#endif
    T value{};
    std::memcpy(&value, bytes.data(), sizeof(T));
    return value;
}

bool readPointField(const std::uint8_t *data,
                    const sensor_msgs::msg::PointField &field,
                    bool bigEndian,
                    float *value)
{
    if (field.datatype == sensor_msgs::msg::PointField::FLOAT32) {
        *value = readNumber<float>(data + field.offset, bigEndian);
        return true;
    }
    if (field.datatype == sensor_msgs::msg::PointField::FLOAT64) {
        *value = static_cast<float>(readNumber<double>(data + field.offset, bigEndian));
        return true;
    }
    return false;
}

std::vector<Point3f> decodePointCloud(const sensor_msgs::msg::PointCloud2 &message,
                                     std::size_t maximumPoints)
{
    const sensor_msgs::msg::PointField *xField = nullptr;
    const sensor_msgs::msg::PointField *yField = nullptr;
    const sensor_msgs::msg::PointField *zField = nullptr;
    for (const auto &field : message.fields) {
        if (field.name == "x")
            xField = &field;
        else if (field.name == "y")
            yField = &field;
        else if (field.name == "z")
            zField = &field;
    }

    if (!xField || !yField || !zField || message.point_step == 0 || message.width == 0
        || message.height == 0) {
        return {};
    }

    const std::size_t total = static_cast<std::size_t>(message.width) * message.height;
    const std::size_t sampleStep = std::max<std::size_t>(1, (total + maximumPoints - 1) / maximumPoints);
    std::vector<Point3f> points;
    points.reserve(std::min(total, maximumPoints));

    for (std::size_t index = 0; index < total; index += sampleStep) {
        const std::size_t row = index / message.width;
        const std::size_t column = index % message.width;
        const std::size_t offset = row * message.row_step + column * message.point_step;
        if (offset + message.point_step > message.data.size())
            continue;

        const auto *data = message.data.data() + offset;
        Point3f point;
        if (!readPointField(data, *xField, message.is_bigendian, &point.x)
            || !readPointField(data, *yField, message.is_bigendian, &point.y)
            || !readPointField(data, *zField, message.is_bigendian, &point.z)) {
            continue;
        }
        if (std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z))
            points.push_back(point);
    }
    return points;
}

QVector3D toQuick3D(const Point3f &point)
{
    return QVector3D(-point.y * kQuick3DUnitsPerMeter,
                     point.z * kQuick3DUnitsPerMeter,
                     -point.x * kQuick3DUnitsPerMeter);
}

QByteArray makeVertexData(const std::vector<Point3f> &points,
                          QVector3D *minimum,
                          QVector3D *maximum)
{
    QByteArray vertices;
    vertices.resize(static_cast<int>(points.size() * 3 * sizeof(float)));
    auto *output = reinterpret_cast<float *>(vertices.data());

    QVector3D boundsMin(std::numeric_limits<float>::max(),
                        std::numeric_limits<float>::max(),
                        std::numeric_limits<float>::max());
    QVector3D boundsMax(std::numeric_limits<float>::lowest(),
                        std::numeric_limits<float>::lowest(),
                        std::numeric_limits<float>::lowest());

    for (const Point3f &point : points) {
        const QVector3D converted = toQuick3D(point);
        *output++ = converted.x();
        *output++ = converted.y();
        *output++ = converted.z();
        boundsMin.setX(std::min(boundsMin.x(), converted.x()));
        boundsMin.setY(std::min(boundsMin.y(), converted.y()));
        boundsMin.setZ(std::min(boundsMin.z(), converted.z()));
        boundsMax.setX(std::max(boundsMax.x(), converted.x()));
        boundsMax.setY(std::max(boundsMax.y(), converted.y()));
        boundsMax.setZ(std::max(boundsMax.z(), converted.z()));
    }

    if (points.empty()) {
        boundsMin = QVector3D(-1.0f, -1.0f, -1.0f);
        boundsMax = QVector3D(1.0f, 1.0f, 1.0f);
    }
    *minimum = boundsMin;
    *maximum = boundsMax;
    return vertices;
}

double quaternionYaw(const geometry_msgs::msg::Quaternion &quaternion)
{
    const double siny = 2.0 * (quaternion.w * quaternion.z + quaternion.x * quaternion.y);
    const double cosy = 1.0 - 2.0 * (quaternion.y * quaternion.y + quaternion.z * quaternion.z);
    return std::atan2(siny, cosy);
}

} // namespace

struct SlamController::RosState
{
    std::shared_ptr<rclcpp::Node> node;
    std::unique_ptr<rclcpp::executors::SingleThreadedExecutor> executor;
    std::thread spinThread;

    rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr worldCloudSubscription;
    rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr alignedCloudSubscription;
    rclcpp::Subscription<sensor_msgs::msg::PointCloud2>::SharedPtr globalMapSubscription;
    rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr slamOdometrySubscription;
    rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr localizationOdometrySubscription;
    rclcpp::Subscription<nav_msgs::msg::Path>::SharedPtr pathSubscription;

    rclcpp::Client<robots_dog_msgs::srv::MapState>::SharedPtr mapStateClient;
    rclcpp::Client<robots_dog_msgs::srv::LocalizationState>::SharedPtr localizationStateClient;
    rclcpp::Client<robots_dog_msgs::srv::LoadMap>::SharedPtr loadMapClient;

    std::mutex mapMutex;
    std::unordered_map<VoxelKey, Point3f, VoxelKeyHash> accumulatedMap;
    qint64 lastMapPublishMs = 0;
    bool mapSaturated = false;
};

SlamController::SlamController(const QString &configFilePath, QObject *parent)
    : QObject(parent)
    , m_settings(std::make_unique<QSettings>(configFilePath, QSettings::IniFormat))
{
    loadConfiguration();

    connect(&m_commandProcess, &QProcess::readyReadStandardOutput, this, [this] {
        appendCommandLog(QString::fromLocal8Bit(m_commandProcess.readAllStandardOutput()));
    });
    connect(&m_commandProcess, &QProcess::readyReadStandardError, this, [this] {
        appendCommandLog(QString::fromLocal8Bit(m_commandProcess.readAllStandardError()));
    });
    connect(&m_commandProcess,
            &QProcess::finished,
            this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                const bool success = exitStatus == QProcess::NormalExit && exitCode == 0;
                finishCommand(success,
                              success ? tr("命令执行完成")
                                      : tr("命令失败，退出码 %1").arg(exitCode));
            });
    connect(&m_commandProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finishCommand(false, tr("无法启动 SSH：%1").arg(m_commandProcess.errorString()));
    });

    m_ageTimer.setInterval(250);
    connect(&m_ageTimer, &QTimer::timeout, this, &SlamController::refreshAges);
    m_ageTimer.start();

    startRos();
}

SlamController::~SlamController()
{
    if (m_commandProcess.state() != QProcess::NotRunning) {
        m_commandProcess.kill();
        m_commandProcess.waitForFinished(1000);
    }
    stopRos();
}

void SlamController::loadConfiguration()
{
    m_remoteHost = m_settings
                       ->value(QStringLiteral("slam/remoteHost"),
                               QStringLiteral("192.168.20.202"))
                       .toString();
    m_remoteUser = m_settings->value(QStringLiteral("slam/remoteUser"), QStringLiteral("jszr"))
                       .toString();
    m_remoteWorkspace = m_settings
                            ->value(QStringLiteral("slam/remoteWorkspace"),
                                    QStringLiteral("/home/jszr/zsibot_roamerx_lite"))
                            .toString();
    m_remoteRosSetup = m_settings
                           ->value(QStringLiteral("slam/remoteRosSetup"),
                                   QStringLiteral("/opt/ros/humble/setup.bash"))
                           .toString();
    m_mapPcdPath = m_settings
                       ->value(QStringLiteral("slam/mapPcdPath"),
                               QStringLiteral("/home/jszr/.jszr/map/map.pcd"))
                       .toString();
    m_mapBundleRoot = m_settings
                          ->value(QStringLiteral("slam/mapBundleRoot"),
                                  QStringLiteral("/home/jszr/l1w-maps"))
                          .toString();
    m_mapSite = m_settings->value(QStringLiteral("slam/mapSite"), QStringLiteral("default"))
                    .toString();
    m_mapCalibrationPath =
        m_settings
            ->value(QStringLiteral("slam/mapCalibrationPath"),
                    QStringLiteral(
                        "/home/jszr/zsibot_roamerx_lite/src/duojin_l1w_slam/config/slam.yaml"))
            .toString();
    m_sshPort = m_settings->value(QStringLiteral("slam/sshPort"), 22).toInt();
    m_rosDomainId = m_settings->value(QStringLiteral("slam/rosDomainId"), 24).toInt();
    m_rmwImplementation = m_settings
                              ->value(QStringLiteral("slam/rmwImplementation"),
                                      QStringLiteral("rmw_zenoh_cpp"))
                              .toString();
    m_zenohEndpoint = m_settings
                          ->value(QStringLiteral("slam/zenohEndpoint"),
                                  QStringLiteral("tcp/%1:7447").arg(m_remoteHost))
                          .toString();
}

void SlamController::persistConfiguration(const QString &key, const QVariant &value)
{
    m_settings->setValue(key, value);
    m_settings->sync();
}

void SlamController::setRemoteHost(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_remoteHost)
        return;
    m_remoteHost = normalized;
    persistConfiguration(QStringLiteral("slam/remoteHost"), normalized);
    emit configurationChanged();
}

void SlamController::setRemoteUser(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_remoteUser)
        return;
    m_remoteUser = normalized;
    persistConfiguration(QStringLiteral("slam/remoteUser"), normalized);
    emit configurationChanged();
}

void SlamController::setRemoteWorkspace(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_remoteWorkspace)
        return;
    m_remoteWorkspace = normalized;
    persistConfiguration(QStringLiteral("slam/remoteWorkspace"), normalized);
    emit configurationChanged();
}

void SlamController::setRemoteRosSetup(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_remoteRosSetup)
        return;
    m_remoteRosSetup = normalized;
    persistConfiguration(QStringLiteral("slam/remoteRosSetup"), normalized);
    emit configurationChanged();
}

void SlamController::setMapPcdPath(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_mapPcdPath)
        return;
    m_mapPcdPath = normalized;
    persistConfiguration(QStringLiteral("slam/mapPcdPath"), normalized);
    emit configurationChanged();
}

void SlamController::setMapBundleRoot(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_mapBundleRoot)
        return;
    m_mapBundleRoot = normalized;
    persistConfiguration(QStringLiteral("slam/mapBundleRoot"), normalized);
    emit configurationChanged();
}

void SlamController::setMapSite(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_mapSite)
        return;
    m_mapSite = normalized;
    persistConfiguration(QStringLiteral("slam/mapSite"), normalized);
    emit configurationChanged();
}

void SlamController::setMapCalibrationPath(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_mapCalibrationPath)
        return;
    m_mapCalibrationPath = normalized;
    persistConfiguration(QStringLiteral("slam/mapCalibrationPath"), normalized);
    emit configurationChanged();
}

QString SlamController::activeMapBundlePath() const
{
    QString root = m_mapBundleRoot;
    while (root.endsWith(QLatin1Char('/')))
        root.chop(1);
    return QStringLiteral("%1/%2/current").arg(root, m_mapSite);
}

void SlamController::setZenohEndpoint(const QString &value)
{
    const QString normalized = value.trimmed();
    if (normalized == m_zenohEndpoint)
        return;
    m_zenohEndpoint = normalized;
    persistConfiguration(QStringLiteral("slam/zenohEndpoint"), normalized);
    emit configurationChanged();
}

void SlamController::setSshPort(int value)
{
    value = std::clamp(value, 1, 65535);
    if (value == m_sshPort)
        return;
    m_sshPort = value;
    persistConfiguration(QStringLiteral("slam/sshPort"), value);
    emit configurationChanged();
}

void SlamController::setRosDomainId(int value)
{
    value = std::clamp(value, 0, 232);
    if (value == m_rosDomainId)
        return;
    m_rosDomainId = value;
    persistConfiguration(QStringLiteral("slam/rosDomainId"), value);
    emit configurationChanged();
}

void SlamController::applyRosEnvironment()
{
    qputenv("RMW_IMPLEMENTATION", m_rmwImplementation.toUtf8());
    qputenv("ROS_DOMAIN_ID", QByteArray::number(m_rosDomainId));
    qputenv("ZENOH_ROUTER_CHECK_ATTEMPTS", QByteArrayLiteral("1"));
    if (!m_zenohEndpoint.isEmpty()) {
        const QString overrideValue = QStringLiteral("mode=\"client\";connect/endpoints=[\"%1\"]")
                                          .arg(m_zenohEndpoint);
        qputenv("ZENOH_CONFIG_OVERRIDE", overrideValue.toUtf8());
    }
}

void SlamController::startRos()
{
    if (m_ros)
        return;

    applyRosEnvironment();
    try {
        if (!rclcpp::ok())
            rclcpp::init(0, nullptr);

        m_ros = std::make_unique<RosState>();
        m_ros->node = std::make_shared<rclcpp::Node>("duojin_l1w_console");

        m_ros->worldCloudSubscription = m_ros->node->create_subscription<sensor_msgs::msg::PointCloud2>(
            "/world_points",
            rclcpp::SensorDataQoS().keep_last(2),
            [this](sensor_msgs::msg::PointCloud2::ConstSharedPtr message) {
                const auto points = decodePointCloud(*message, kMaximumCurrentPoints);
                QVector3D minimum;
                QVector3D maximum;
                const QByteArray vertices = makeVertexData(points, &minimum, &maximum);
                const qint64 now = QDateTime::currentMSecsSinceEpoch();

                std::vector<Point3f> mapSnapshot;
                bool publishMap = false;
                bool saturated = false;
                {
                    std::lock_guard<std::mutex> lock(m_ros->mapMutex);
                    for (const Point3f &point : points) {
                        const VoxelKey key{static_cast<int>(std::floor(point.x / kMapVoxelSizeMeters)),
                                           static_cast<int>(std::floor(point.y / kMapVoxelSizeMeters)),
                                           static_cast<int>(std::floor(point.z / kMapVoxelSizeMeters))};
                        if (m_ros->accumulatedMap.find(key) != m_ros->accumulatedMap.end())
                            continue;
                        if (m_ros->accumulatedMap.size() >= kMaximumMapPoints) {
                            m_ros->mapSaturated = true;
                            break;
                        }
                        m_ros->accumulatedMap.emplace(key, point);
                    }
                    saturated = m_ros->mapSaturated;
                    if (now - m_ros->lastMapPublishMs >= kMapPublishIntervalMs) {
                        m_ros->lastMapPublishMs = now;
                        mapSnapshot.reserve(m_ros->accumulatedMap.size());
                        for (const auto &entry : m_ros->accumulatedMap)
                            mapSnapshot.push_back(entry.second);
                        publishMap = true;
                    }
                }

                QMetaObject::invokeMethod(this,
                                          [this, vertices, minimum, maximum, now, saturated] {
                                              if (m_lastWorldCloudMs > 0) {
                                                  const qint64 delta = now - m_lastWorldCloudMs;
                                                  if (delta > 0) {
                                                      const double instantaneous = 1000.0 / delta;
                                                      m_cloudRate = m_cloudRate <= 0.0
                                                                        ? instantaneous
                                                                        : m_cloudRate * 0.8 + instantaneous * 0.2;
                                                  }
                                              }
                                              m_lastWorldCloudMs = now;
                                              m_currentPoints = vertices.size()
                                                                / static_cast<int>(3 * sizeof(float));
                                              m_mapSaturated = saturated;
                                              emit worldCloudReady(vertices, minimum, maximum);
                                              emit telemetryChanged();
                                          },
                                          Qt::QueuedConnection);

                if (publishMap) {
                    QVector3D mapMinimum;
                    QVector3D mapMaximum;
                    const QByteArray mapVertices = makeVertexData(mapSnapshot, &mapMinimum, &mapMaximum);
                    QMetaObject::invokeMethod(this,
                                              [this, mapVertices, mapMinimum, mapMaximum] {
                                                  m_accumulatedPoints = mapVertices.size()
                                                                        / static_cast<int>(3 * sizeof(float));
                                                  emit accumulatedCloudReady(mapVertices,
                                                                             mapMinimum,
                                                                             mapMaximum);
                                                  emit telemetryChanged();
                                              },
                                              Qt::QueuedConnection);
                }
            });

        m_ros->alignedCloudSubscription = m_ros->node->create_subscription<sensor_msgs::msg::PointCloud2>(
            "/aligned_points",
            rclcpp::QoS(3).reliable(),
            [this](sensor_msgs::msg::PointCloud2::ConstSharedPtr message) {
                const auto points = decodePointCloud(*message, kMaximumCurrentPoints);
                QVector3D minimum;
                QVector3D maximum;
                const QByteArray vertices = makeVertexData(points, &minimum, &maximum);
                QMetaObject::invokeMethod(this,
                                          [this, vertices, minimum, maximum] {
                                              emit alignedCloudReady(vertices, minimum, maximum);
                                          },
                                          Qt::QueuedConnection);
            });

        m_ros->globalMapSubscription = m_ros->node->create_subscription<sensor_msgs::msg::PointCloud2>(
            "/global_map_points",
            rclcpp::QoS(1).reliable(),
            [this](sensor_msgs::msg::PointCloud2::ConstSharedPtr message) {
                const auto points = decodePointCloud(*message, kMaximumMapPoints);
                QVector3D minimum;
                QVector3D maximum;
                const QByteArray vertices = makeVertexData(points, &minimum, &maximum);
                QMetaObject::invokeMethod(this,
                                          [this, vertices, minimum, maximum] {
                                              emit globalMapCloudReady(vertices, minimum, maximum);
                                          },
                                          Qt::QueuedConnection);
            });

        const auto updatePose = [this](const nav_msgs::msg::Odometry &message, bool localization) {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            const double x = message.pose.pose.position.x;
            const double y = message.pose.pose.position.y;
            const double z = message.pose.pose.position.z;
            const double heading = quaternionYaw(message.pose.pose.orientation);
            QMetaObject::invokeMethod(this,
                                      [this, localization, now, x, y, z, heading] {
                                          if (localization)
                                              m_lastLocalizationPoseMs = now;
                                          else
                                              m_lastSlamPoseMs = now;
                                          m_positionX = x;
                                          m_positionY = y;
                                          m_positionZ = z;
                                          m_yaw = heading;
                                          emit telemetryChanged();
                                      },
                                      Qt::QueuedConnection);
        };

        m_ros->slamOdometrySubscription = m_ros->node->create_subscription<nav_msgs::msg::Odometry>(
            "/slam_odom",
            rclcpp::QoS(10).reliable(),
            [updatePose](nav_msgs::msg::Odometry::ConstSharedPtr message) {
                updatePose(*message, false);
            });
        m_ros->localizationOdometrySubscription = m_ros->node->create_subscription<nav_msgs::msg::Odometry>(
            "/odom/localization_odom",
            rclcpp::QoS(10).reliable(),
            [updatePose](nav_msgs::msg::Odometry::ConstSharedPtr message) {
                updatePose(*message, true);
            });
        m_ros->pathSubscription = m_ros->node->create_subscription<nav_msgs::msg::Path>(
            "/path",
            rclcpp::QoS(5).reliable(),
            [this](nav_msgs::msg::Path::ConstSharedPtr message) {
                std::vector<Point3f> points;
                const std::size_t total = message->poses.size();
                const std::size_t step = std::max<std::size_t>(1,
                                                                (total + kMaximumPathPoints - 1)
                                                                    / kMaximumPathPoints);
                points.reserve(std::min(total, kMaximumPathPoints));
                for (std::size_t index = 0; index < total; index += step) {
                    const auto &position = message->poses[index].pose.position;
                    points.push_back(Point3f{static_cast<float>(position.x),
                                             static_cast<float>(position.y),
                                             static_cast<float>(position.z + 0.03)});
                }
                QVector3D minimum;
                QVector3D maximum;
                const QByteArray vertices = makeVertexData(points, &minimum, &maximum);
                QMetaObject::invokeMethod(this,
                                          [this, vertices, minimum, maximum] {
                                              m_pathPoints = vertices.size()
                                                             / static_cast<int>(3 * sizeof(float));
                                              emit pathReady(vertices, minimum, maximum);
                                              emit telemetryChanged();
                                          },
                                          Qt::QueuedConnection);
            });

        m_ros->mapStateClient = m_ros->node->create_client<robots_dog_msgs::srv::MapState>(
            "/slam_state_service");
        m_ros->localizationStateClient =
            m_ros->node->create_client<robots_dog_msgs::srv::LocalizationState>(
                "/localization_state/service");
        m_ros->loadMapClient = m_ros->node->create_client<robots_dog_msgs::srv::LoadMap>(
            "/load_map_service");

        rclcpp::ExecutorOptions executorOptions;
        m_ros->executor = std::make_unique<rclcpp::executors::SingleThreadedExecutor>(executorOptions);
        m_ros->executor->add_node(m_ros->node);
        m_ros->spinThread = std::thread([this] {
            try {
                m_ros->executor->spin();
            } catch (const std::exception &error) {
                QMetaObject::invokeMethod(this,
                                          [this, message = QString::fromUtf8(error.what())] {
                                              appendCommandLog(tr("ROS 执行器异常：%1").arg(message));
                                          },
                                          Qt::QueuedConnection);
            }
        });

        m_rosReady = true;
        appendCommandLog(tr("ROS 2 已启动：%1，Domain %2，Zenoh %3")
                             .arg(m_rmwImplementation)
                             .arg(m_rosDomainId)
                             .arg(m_zenohEndpoint));
        emit telemetryChanged();
    } catch (const std::exception &error) {
        m_ros.reset();
        m_rosReady = false;
        appendCommandLog(tr("ROS 2 初始化失败：%1").arg(QString::fromUtf8(error.what())));
        emit telemetryChanged();
    }
}

void SlamController::stopRos()
{
    if (m_ros) {
        if (m_ros->executor)
            m_ros->executor->cancel();
        if (m_ros->spinThread.joinable())
            m_ros->spinThread.join();
        m_ros.reset();
    }
    if (rclcpp::ok())
        rclcpp::shutdown();
    m_rosReady = false;
    m_dataConnected = false;
    m_slamDataActive = false;
    m_localizationDataActive = false;
    emit telemetryChanged();
}

void SlamController::restartRos()
{
    if (m_commandRunning)
        return;
    appendCommandLog(tr("正在按当前配置重启本机 ROS 连接……"));
    stopRos();
    startRos();
}

void SlamController::refreshAges()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int cloudAge = m_lastWorldCloudMs > 0
                             ? static_cast<int>(std::min<qint64>(now - m_lastWorldCloudMs,
                                                                 std::numeric_limits<int>::max()))
                             : -1;
    const bool slamActive = m_lastSlamPoseMs > 0 && now - m_lastSlamPoseMs < kDataTimeoutMs;
    const bool localizationActive = m_lastLocalizationPoseMs > 0
                                    && now - m_lastLocalizationPoseMs < kDataTimeoutMs;
    const bool connected = (cloudAge >= 0 && cloudAge < kDataTimeoutMs) || slamActive
                           || localizationActive;

    if (cloudAge == m_cloudAgeMs && slamActive == m_slamDataActive
        && localizationActive == m_localizationDataActive && connected == m_dataConnected) {
        return;
    }
    m_cloudAgeMs = cloudAge;
    m_slamDataActive = slamActive;
    m_localizationDataActive = localizationActive;
    m_dataConnected = connected;
    emit telemetryChanged();
}

void SlamController::clearAccumulatedMap()
{
    if (m_ros) {
        std::lock_guard<std::mutex> lock(m_ros->mapMutex);
        m_ros->accumulatedMap.clear();
        m_ros->mapSaturated = false;
        m_ros->lastMapPublishMs = 0;
    }
    m_accumulatedPoints = 0;
    m_mapSaturated = false;
    emit accumulatedCloudReady(QByteArray(), QVector3D(-1, -1, -1), QVector3D(1, 1, 1));
    emit telemetryChanged();
    appendCommandLog(tr("已清空本机累计地图预览；NX 上的地图不受影响。"));
}

void SlamController::beginCommand(const QString &title)
{
    if (m_commandRunning)
        return;
    m_commandRunning = true;
    m_lastCommandSucceeded = true;
    m_commandTitle = title;
    appendCommandLog(QStringLiteral("\n[%1] %2")
                         .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), title));
    emit commandChanged();
}

void SlamController::finishCommand(bool succeeded, const QString &summary)
{
    if (!m_commandRunning && m_commandTitle.isEmpty())
        return;
    m_commandRunning = false;
    m_lastCommandSucceeded = succeeded;
    appendCommandLog(QStringLiteral("[%1] %2").arg(succeeded ? tr("成功") : tr("失败"), summary));
    emit commandChanged();
}

void SlamController::appendCommandLog(const QString &line)
{
    QString normalized = line;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    if (!normalized.endsWith(QLatin1Char('\n')))
        normalized.append(QLatin1Char('\n'));
    m_commandLog.append(normalized);
    constexpr int maximumCharacters = 50000;
    if (m_commandLog.size() > maximumCharacters)
        m_commandLog.remove(0, m_commandLog.size() - maximumCharacters);
    emit commandChanged();
}

void SlamController::clearCommandLog()
{
    m_commandLog.clear();
    emit commandChanged();
}

void SlamController::cancelCommand()
{
    if (m_commandProcess.state() == QProcess::NotRunning)
        return;
    appendCommandLog(tr("正在取消本机 SSH 等待；已脱离的 NX 进程不会被强制终止。"));
    m_commandProcess.kill();
}

bool SlamController::validateRemoteConfiguration(QString *error) const
{
    static const QRegularExpression hostPattern(QStringLiteral("^[A-Za-z0-9_.:-]+$"));
    static const QRegularExpression userPattern(QStringLiteral("^[A-Za-z0-9_.-]+$"));
    static const QRegularExpression sitePattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$"));
    if (!hostPattern.match(m_remoteHost).hasMatch()) {
        *error = tr("NX 地址格式不正确");
        return false;
    }
    if (!userPattern.match(m_remoteUser).hasMatch()) {
        *error = tr("SSH 用户名格式不正确");
        return false;
    }
    const QStringList absolutePaths{
        m_remoteWorkspace,
        m_remoteRosSetup,
        m_mapPcdPath,
        m_mapBundleRoot,
        m_mapCalibrationPath,
    };
    for (const QString &path : absolutePaths) {
        if (!path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char('\n'))) {
            *error = tr("NX 工作区、ROS setup 和地图路径必须是绝对路径");
            return false;
        }
    }
    if (!sitePattern.match(m_mapSite).hasMatch()) {
        *error = tr("地图站点只能包含字母、数字、点、下划线和连字符");
        return false;
    }
    return true;
}

QString SlamController::remoteEnvironment() const
{
    return QStringLiteral("set -e; source %1; cd %2; source install/setup.bash; "
                          "export RMW_IMPLEMENTATION=%3 ROS_DOMAIN_ID=%4 SDK_CLIENT_IP=127.0.0.1; ")
        .arg(shellQuote(m_remoteRosSetup),
             shellQuote(m_remoteWorkspace),
             shellQuote(m_rmwImplementation),
             QString::number(m_rosDomainId));
}

QString SlamController::commonSdkStackCommand(bool waitForSensors,
                                               bool requireRobotState) const
{
    QString command = QStringLiteral(
        "mkdir -p ~/.ros/l1w-console; "
        "echo '[1/4] 检查 Zenoh Router'; "
        "if pgrep -f '[r]mw_zenoh_cpp rmw_zenohd' >/dev/null; then "
        "echo 'Zenoh Router 已在运行'; else "
        "nohup ros2 run rmw_zenoh_cpp rmw_zenohd "
        "> ~/.ros/l1w-console/zenoh.log 2>&1 </dev/null & "
        "echo \"Zenoh Router PID=$!\"; fi; "
        "echo '[2/4] 检查 Robot Forward'; "
        "if pgrep -f '[r]obot_forward/lib/robot_forward/robot_forward' >/dev/null; then "
        "echo 'Robot Forward 已在运行'; else "
        "source /opt/robot/robot-forward/install/setup.bash; "
        "nohup /opt/robot/robot-forward/install/robot_forward/lib/robot_forward/robot_forward "
        "> ~/.ros/l1w-console/robot_forward.log 2>&1 </dev/null & "
        "echo \"Robot Forward PID=$!\"; fi; "
        "echo '[3/4] 检查唯一 SDK 状态/运动代理'; "
        "pkill -INT -f '[v]el_cmd_udp_pub' >/dev/null 2>&1 || true; "
        "if pgrep -f '[l]1w_robot_agent' >/dev/null; then "
        "echo 'L1W Robot Agent 已在运行'; else "
        "nohup ros2 launch duojin_l1w_motion robot_agent.launch.py "
        "> ~/.ros/l1w-console/robot_agent.log 2>&1 </dev/null & "
        "echo \"Robot Agent PID=$!\"; fi; ");

    if (!waitForSensors) {
        command += QStringLiteral("echo '[4/4] 通信基础已启动'; ");
        return command;
    }

    command += QStringLiteral(
        "echo '[4/4] 验证 SDK 数据活动'; "
        "if ! timeout 12 ros2 topic echo /front_lidar --once "
        ">/dev/null 2>&1; then "
        "echo '/front_lidar 无有效数据，请检查 Robot Forward 和 ROS Domain'; "
        "exit 1; fi; "
        "if ! timeout 8 ros2 topic echo /front_lidar/imu --once "
        ">/dev/null 2>&1; then "
        "echo '/front_lidar/imu 无有效数据，请检查 Robot Forward 和 ROS Domain'; "
        "exit 1; fi; "
        "echo 'SDK 数据链路已就绪（LiDAR + IMU）'; ");
    if (requireRobotState) {
        command += QStringLiteral(
            "if ! timeout 8 ros2 topic echo /state/odom --once "
            ">/dev/null 2>&1; then "
            "echo '/state/odom 无有效数据，请检查 Robot Agent 网络参数和 SDK 连接'; "
            "exit 1; fi; "
            "echo '本体里程计链路已就绪'; ");
    }
    return command;
}

QString SlamController::validateActiveMapBundleCommand() const
{
    return QStringLiteral(
               "active_bundle=%1; "
               "if [ ! -L \"$active_bundle\" ]; then "
               "echo '没有已激活地图包：'\"$active_bundle\"; "
               "echo '请先校验、审核并激活建图生成的 draft 地图包'; exit 1; fi; "
               "active_bundle=\"$(readlink -f \"$active_bundle\")\"; "
               "ros2 run duojin_l1w_map_manager l1w-map-bundle validate "
               "\"$active_bundle\" --require-approved >/dev/null; "
               "map_pcd=\"$active_bundle/localization/map.pcd\"; "
               "map_yaml=\"$active_bundle/navigation/map.yaml\"; "
               "echo '已验证地图包：'\"$active_bundle\"; ")
        .arg(shellQuote(activeMapBundlePath()));
}

QString SlamController::waitForServiceCommand(const QString &serviceName,
                                              int timeoutSeconds) const
{
    return QStringLiteral(
               "service_ready=0; "
               "for attempt in $(seq 1 %1); do "
               "if ros2 service list 2>/dev/null | grep -qx %2; then "
               "service_ready=1; break; fi; "
               "sleep 1; "
               "done; "
               "if [ \"$service_ready\" -ne 1 ]; then "
               "echo '等待服务超时：%3'; exit 1; fi; ")
        .arg(std::max(timeoutSeconds, 1))
        .arg(shellQuote(serviceName), serviceName);
}

QStringList SlamController::sshArguments(const QString &body) const
{
    QStringList arguments{
        QStringLiteral("-p"),
        QString::number(m_sshPort),
        QStringLiteral("-o"),
        QStringLiteral("BatchMode=yes"),
        QStringLiteral("-o"),
        QStringLiteral("ConnectTimeout=6"),
        QStringLiteral("-o"),
        QStringLiteral("ServerAliveInterval=5"),
    };
    if (QFileInfo::exists(QStringLiteral("/ssh/known_hosts"))) {
        arguments << QStringLiteral("-o") << QStringLiteral("UserKnownHostsFile=/ssh/known_hosts");
    }
    if (QFileInfo::exists(QStringLiteral("/ssh/id_ed25519")))
        arguments << QStringLiteral("-i") << QStringLiteral("/ssh/id_ed25519");
    else if (QFileInfo::exists(QStringLiteral("/ssh/id_rsa")))
        arguments << QStringLiteral("-i") << QStringLiteral("/ssh/id_rsa");

    arguments << QStringLiteral("%1@%2").arg(m_remoteUser, m_remoteHost)
              << QStringLiteral("bash -lc %1").arg(shellQuote(body));
    return arguments;
}

void SlamController::runRemoteCommand(const QString &title, const QString &body)
{
    if (m_commandRunning)
        return;
    QString error;
    if (!validateRemoteConfiguration(&error)) {
        beginCommand(title);
        finishCommand(false, error);
        return;
    }

    beginCommand(title);
    appendCommandLog(tr("目标：%1@%2:%3").arg(m_remoteUser, m_remoteHost).arg(m_sshPort));
    m_commandProcess.setProgram(QStringLiteral("ssh"));
    m_commandProcess.setArguments(sshArguments(body));
    m_commandProcess.start();
}

void SlamController::prepareSdkStack()
{
    runRemoteCommand(tr("一键准备 SDK 链路"),
                     remoteEnvironment() + commonSdkStackCommand(true));
}

void SlamController::startMappingWorkflow()
{
    runRemoteCommand(
        tr("一键开始建图"),
        remoteEnvironment() + commonSdkStackCommand(true)
            + QStringLiteral(
                "echo '[4/6] 停止互斥的定位与导航任务'; "
                "bash script/bash/start_navigation.sh stop >/dev/null 2>&1 || true; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_navigation navigation.launch.py' || true; "
                "pkill -INT -f '[s]afety_supervisor' || true; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_localization localization.launch.py' || true; "
                "pkill -INT -f '[r]os2 launch localization localization.launch.py' || true; "
                "pkill -INT -f '[m]ap_odom_corrector' || true; "
                "pkill -INT -f '[l]ocalization/localization_node' || true; "
                "echo '[5/6] 以干净进程启动 SLAM'; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_slam slam.launch.py' || true; "
                "pkill -INT -f '[r]obot_slam/mapping' || true; "
                "for attempt in $(seq 1 20); do "
                "pgrep -f '[r]obot_slam/mapping' >/dev/null || break; sleep 0.25; done; "
                "if pgrep -f '[r]obot_slam/mapping' >/dev/null; then "
                "echo '旧 SLAM 进程未能退出，拒绝复用以避免地图串批'; exit 1; fi; "
                "nohup ros2 launch duojin_l1w_slam slam.launch.py "
                "> ~/.ros/l1w-console/slam.log 2>&1 </dev/null & "
                "echo \"SLAM PID=$!\"; "
                "echo '[6/7] 等待服务并验证传感器时序'; ")
            + waitForServiceCommand(QStringLiteral("/slam_state_service"), 25)
            + QStringLiteral(
                "ros2 run duojin_l1w_bringup l1w-sensor-preflight --ros-args "
                "-p timeout_sec:=12.0 "
                "-p report_path:=~/.ros/l1w-console/sensor-preflight.json; "
                "echo '[7/7] 传感器预检通过，进入 ACTIVE'; "
                "ros2 service call /slam_state_service robots_dog_msgs/srv/MapState "
                "'{data: 3}'; "
                "echo '建图任务已启动'; "));
}

void SlamController::saveMappingWorkflow()
{
    const QString sourceDirectory = QFileInfo(m_mapPcdPath).path();
    runRemoteCommand(
        tr("保存地图并结束建图"),
        remoteEnvironment()
            + QStringLiteral(
                  "map_source=%1; bundle_root=%2; map_site=%3; calibration=%4; "
                  "test -f \"$calibration\" || { echo '标定/建图配置不存在：'\"$calibration\"; "
                  "exit 1; }; "
                  "ros2 run duojin_l1w_map_manager l1w-map-bundle --help "
                  ">/dev/null 2>&1 || { echo 'duojin_l1w_map_manager 未安装，请先在 NX 工作区构建'; "
                  "exit 1; }; "
                  "save_sentinel=\"$(mktemp)\"; "
                  "trap 'rm -f \"$save_sentinel\"' EXIT; "
                  "echo '[1/4] 等待 SLAM 状态服务'; ")
                  .arg(shellQuote(sourceDirectory),
                       shellQuote(m_mapBundleRoot),
                       shellQuote(m_mapSite),
                       shellQuote(m_mapCalibrationPath))
            + waitForServiceCommand(QStringLiteral("/slam_state_service"), 8)
            + QStringLiteral(
                "echo '[2/4] 请求写入 PCD、PGM、YAML 与轨迹'; "
                "ros2 service call /slam_state_service robots_dog_msgs/srv/MapState "
                "'{data: 5}'; "
                "echo '[3/4] 等待地图文件完整落盘'; "
                "map_ready=0; "
                "for attempt in $(seq 1 120); do "
                "if [ -f \"$map_source/map.pcd\" ] "
                "&& [ -f \"$map_source/map.pgm\" ] "
                "&& [ -f \"$map_source/map.yaml\" ] "
                "&& [ \"$map_source/map.pcd\" -nt \"$save_sentinel\" ] "
                "&& [ \"$map_source/map.pgm\" -nt \"$save_sentinel\" ] "
                "&& [ \"$map_source/map.yaml\" -nt \"$save_sentinel\" ]; then "
                "map_ready=1; break; fi; sleep 1; done; "
                "if [ \"$map_ready\" -ne 1 ]; then "
                "echo '地图保存超时或产物不完整：'\"$map_source\"; exit 1; fi; "
                "echo '[4/4] 创建带校验和的 draft 地图包'; "
                "map_id=\"$(date -u +%Y%m%dT%H%M%SZ)\"; "
                "bundle_path=\"$(ros2 run duojin_l1w_map_manager l1w-map-bundle create "
                "--source \"$map_source\" --root \"$bundle_root\" --site \"$map_site\" "
                "--map-id \"$map_id\" --calibration \"$calibration\" "
                "--robot-model 'DuoJin L1W' --mapping-software duojin_l1w_slam "
                "--mapping-version 0.1.0 --height-min -0.1 --height-max 2.0)\"; "
                "echo 'draft 地图包已生成：'\"$bundle_path\"; "
                "echo '审核后执行 l1w-map-bundle approve 和 activate；SLAM 已返回 READY'; "));
}

void SlamController::startLocalizationWorkflow()
{
    runRemoteCommand(
        tr("一键加载地图并定位"),
        remoteEnvironment() + validateActiveMapBundleCommand()
            + commonSdkStackCommand(true, true)
            + QStringLiteral(
                "echo '[4/7] 停止互斥的建图与导航任务'; "
                "bash script/bash/start_navigation.sh stop >/dev/null 2>&1 || true; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_slam slam.launch.py' || true; "
                "pkill -INT -f '[r]obot_slam/mapping' || true; "
                "echo '[5/7] 启动定位进程'; "
                "if pgrep -f '[d]uojin_l1w_localization localization.launch.py' >/dev/null; then "
                "echo '定位进程已在运行'; else "
                "nohup ros2 launch duojin_l1w_localization localization.launch.py "
                "> ~/.ros/l1w-console/localization.log 2>&1 </dev/null & "
                "echo \"Localization PID=$!\"; fi; "
                "echo '[6/7] 等待定位服务'; ")
            + waitForServiceCommand(QStringLiteral("/load_map_service"), 25)
            + waitForServiceCommand(QStringLiteral("/localization_state/service"), 8)
            + QStringLiteral(
                "echo '[7/7] 加载 PCD 并进入 READY'; "
                "ros2 run duojin_l1w_bringup l1w-map-loader --ros-args "
                "-p pcd_path:=\"$map_pcd\" -p service_timeout:=25.0 "
                "-p response_timeout:=90.0 -p tracking_timeout:=30.0; "
                "localization_ready=0; "
                "for attempt in $(seq 1 20); do "
                "if timeout 2 ros2 topic echo /localization_info --field status --once "
                "2>/dev/null | grep -Eq '^[[:space:]]*[23][[:space:]]*$'; then "
                "localization_ready=1; break; fi; sleep 1; done; "
                "if [ \"$localization_ready\" -ne 1 ]; then "
                "echo '定位未进入 INIT_SUCCESS/TRACKING，拒绝宣告就绪'; exit 1; fi; "
                "echo '定位任务已启动，地图包：'\"$active_bundle\"; "));
}

void SlamController::startNavigationWorkflow()
{
    runRemoteCommand(
        tr("检查并启动导航"),
        remoteEnvironment() + validateActiveMapBundleCommand()
            + commonSdkStackCommand(true, true)
            + QStringLiteral(
                "echo '[4/7] 停止互斥的建图任务'; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_slam slam.launch.py' || true; "
                "pkill -INT -f '[r]obot_slam/mapping' || true; "
                "echo '[5/7] 启动仓库内 LiDAR 障碍投影'; "
                "if pgrep -f '[p]ointcloud_to_laserscan_node' >/dev/null; then "
                "echo 'LiDAR 障碍投影已在运行'; else "
                "nohup ros2 launch duojin_l1w_sensor_adapter "
                "lidar_to_laserscan.launch.py "
                "> ~/.ros/l1w-console/sensor_adapter.log 2>&1 </dev/null & "
                "echo \"Sensor Adapter PID=$!\"; fi; "
                "echo '[6/7] 验证 LaserScan、TF 与导航里程计契约'; "
                "if ! timeout 12 ros2 topic echo /laser_scan --once "
                ">/dev/null 2>&1; then "
                "echo '/laser_scan 无有效数据；请检查 LiDAR 到 base_link 的 TF 和高度切片'; "
                "exit 1; fi; "
                "if ! timeout 8 ros2 run tf2_ros tf2_echo map base_link "
                "2>/dev/null | grep -m1 -q 'Translation:'; then "
                "echo '缺少 map → base_link TF，拒绝启动自主导航'; exit 1; fi; "
                "if ! timeout 8 ros2 run tf2_ros tf2_echo odom base_link "
                "2>/dev/null | grep -m1 -q 'Translation:'; then "
                "echo '缺少 odom → base_link TF，需先接入连续本体里程计'; exit 1; fi; "
                "if ! timeout 8 ros2 topic echo /state/odom --once "
                ">/dev/null 2>&1; then "
                "echo '/state/odom 没有有效数据，拒绝启动自主导航'; exit 1; fi; "
                "echo '[7/7] 启动安全监督器与仓库自有导航入口'; "
                "if pgrep -f '[s]afety_supervisor' >/dev/null; then "
                "echo '安全监督器已在运行'; else "
                "nohup ros2 launch duojin_l1w_safety safety.launch.py "
                "> ~/.ros/l1w-console/safety.log 2>&1 </dev/null & fi; "
                "if pgrep -f '[d]uojin_l1w_navigation navigation.launch.py' >/dev/null; then "
                "echo '导航栈已在运行'; else "
                "nohup ros2 launch duojin_l1w_navigation navigation.launch.py "
                "map:=\"$map_yaml\" "
                "> ~/.ros/l1w-console/navigation.log 2>&1 </dev/null & "
                "echo \"Navigation PID=$!\"; fi; "
                "echo '导航已启动，但软件急停默认保持；现场确认后显式调用 "
                "/safety/set_emergency_stop 解除'; "
                "echo '地图包：'\"$active_bundle\"; "));
}

void SlamController::stopActiveWorkflow()
{
    runRemoteCommand(
        tr("停止全部任务"),
        remoteEnvironment()
            + QStringLiteral(
                "echo '[1/4] 停止导航栈'; "
                "bash script/bash/start_navigation.sh stop || true; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_navigation navigation.launch.py' || true; "
                "pkill -INT -f '[s]afety_supervisor' || true; "
                "echo '[2/4] 停止 LiDAR 障碍投影'; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_sensor_adapter "
                "lidar_to_laserscan.launch.py' || true; "
                "pkill -INT -f '[p]ointcloud_to_laserscan_node' || true; "
                "echo '[3/4] 停止定位进程'; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_localization localization.launch.py' || true; "
                "pkill -INT -f '[r]os2 launch localization localization.launch.py' || true; "
                "pkill -INT -f '[m]ap_odom_corrector' || true; "
                "pkill -INT -f '[l]ocalization/localization_node' || true; "
                "echo '[4/4] 停止 SLAM 进程'; "
                "pkill -INT -f '[r]os2 launch duojin_l1w_slam slam.launch.py' || true; "
                "pkill -INT -f '[r]obot_slam/mapping' || true; "
                "echo '建图、定位与导航任务已停止；通信基础保持运行'; "));
}

void SlamController::startZenohRouter()
{
    runRemoteCommand(tr("启动 Zenoh Router"),
                     remoteEnvironment()
                         + QStringLiteral("mkdir -p ~/.ros/l1w-console; "
                                          "if pgrep -f '[r]mw_zenoh_cpp rmw_zenohd' >/dev/null; then "
                                          "echo 'Zenoh Router 已在运行'; else "
                                          "nohup ros2 run rmw_zenoh_cpp rmw_zenohd "
                                          "> ~/.ros/l1w-console/zenoh.log 2>&1 </dev/null & "
                                          "echo \"Zenoh Router PID=$!\"; fi"));
}

void SlamController::stopZenohRouter()
{
    runRemoteCommand(tr("停止 Zenoh Router"),
                     remoteEnvironment()
                         + QStringLiteral("pkill -INT -f '[r]mw_zenoh_cpp rmw_zenohd' || true; "
                                          "echo 'Zenoh Router 停止信号已发送'"));
}

void SlamController::startRobotForward()
{
    runRemoteCommand(tr("启动 Robot Forward"),
                     remoteEnvironment()
                         + QStringLiteral("mkdir -p ~/.ros/l1w-console; "
                                          "if pgrep -f '[r]obot_forward/lib/robot_forward/robot_forward' >/dev/null; then "
                                          "echo 'Robot Forward 已在运行'; else "
                                          "source /opt/robot/robot-forward/install/setup.bash; "
                                          "nohup /opt/robot/robot-forward/install/robot_forward/lib/robot_forward/robot_forward "
                                          "> ~/.ros/l1w-console/robot_forward.log 2>&1 </dev/null & "
                                          "echo \"Robot Forward PID=$!\"; fi"));
}

void SlamController::stopRobotForward()
{
    runRemoteCommand(tr("停止 Robot Forward"),
                     remoteEnvironment()
                         + QStringLiteral("pkill -INT -f '[r]obot_forward/lib/robot_forward/robot_forward' || true; "
                                          "echo 'Robot Forward 停止信号已发送'"));
}

void SlamController::startSlamProcess()
{
    runRemoteCommand(tr("启动 SLAM 进程"),
                     remoteEnvironment()
                         + QStringLiteral("mkdir -p ~/.ros/l1w-console; "
                                          "if pgrep -f '[r]obot_slam/mapping' >/dev/null; then "
                                          "echo 'SLAM 已在运行'; else "
                                          "nohup ros2 launch duojin_l1w_slam slam.launch.py "
                                          "> ~/.ros/l1w-console/slam.log 2>&1 </dev/null & "
                                          "echo \"SLAM PID=$!\"; fi"));
}

void SlamController::stopSlamProcess()
{
    runRemoteCommand(tr("停止 SLAM 进程"),
                     remoteEnvironment()
                         + QStringLiteral("pkill -INT -f '[r]os2 launch duojin_l1w_slam slam.launch.py' || true; "
                                          "pkill -INT -f '[r]obot_slam/mapping' || true; "
                                          "echo 'SLAM 停止信号已发送'"));
}

void SlamController::startNavigationProcess()
{
    startNavigationWorkflow();
}

void SlamController::stopNavigationProcess()
{
    runRemoteCommand(tr("停止导航栈"),
                     remoteEnvironment()
                         + QStringLiteral(
                             "bash script/bash/start_navigation.sh stop || true; "
                             "pkill -INT -f '[r]os2 launch duojin_l1w_navigation "
                             "navigation.launch.py' || true; "
                             "pkill -INT -f '[s]afety_supervisor' || true"));
}

void SlamController::startLocalizationProcess()
{
    runRemoteCommand(tr("启动定位进程"),
                     remoteEnvironment()
                         + QStringLiteral("mkdir -p ~/.ros/l1w-console; "
                                          "if pgrep -f '[d]uojin_l1w_localization localization.launch.py' >/dev/null; then "
                                          "echo '定位进程已在运行'; else "
                                          "nohup ros2 launch duojin_l1w_localization localization.launch.py "
                                          "> ~/.ros/l1w-console/localization.log 2>&1 </dev/null & "
                                          "echo \"Localization PID=$!\"; fi"));
}

void SlamController::stopLocalizationProcess()
{
    runRemoteCommand(tr("停止定位进程"),
                     remoteEnvironment()
                         + QStringLiteral("pkill -INT -f '[r]os2 launch localization localization.launch.py' || true; "
                                          "pkill -INT -f '[r]os2 launch duojin_l1w_localization localization.launch.py' || true; "
                                          "pkill -INT -f '[m]ap_odom_corrector' || true; "
                                          "pkill -INT -f '[l]ocalization/localization_node' || true; "
                                          "echo '定位停止信号已发送'"));
}

void SlamController::callMapStateService(quint8 state, const QString &title)
{
    if (m_commandRunning)
        return;
    beginCommand(title);
    if (!m_ros || !m_ros->mapStateClient || !m_ros->mapStateClient->service_is_ready()) {
        finishCommand(false, tr("/slam_state_service 不可用，请先启动 NX 上的 SLAM 进程"));
        return;
    }

    auto request = std::make_shared<robots_dog_msgs::srv::MapState::Request>();
    request->data = state;
    QPointer<SlamController> guard(this);
    m_ros->mapStateClient->async_send_request(
        request,
        [guard](rclcpp::Client<robots_dog_msgs::srv::MapState>::SharedFuture future) {
            if (!guard)
                return;
            const auto response = future.get();
            QMetaObject::invokeMethod(guard.data(),
                                      [guard, response] {
                                          if (guard)
                                              guard->finishCommand(response->success,
                                                                   QString::fromStdString(response->message));
                                      },
                                      Qt::QueuedConnection);
        });
}

void SlamController::startMapping()
{
    callMapStateService(3, tr("开始建图"));
}

void SlamController::setMappingReady()
{
    callMapStateService(2, tr("暂停建图并进入 READY"));
}

void SlamController::saveMap()
{
    callMapStateService(5, tr("保存地图"));
}

void SlamController::callLocalizationStateService(quint8 state, const QString &title)
{
    if (m_commandRunning)
        return;
    beginCommand(title);
    if (!m_ros || !m_ros->localizationStateClient
        || !m_ros->localizationStateClient->service_is_ready()) {
        finishCommand(false, tr("/localization_state/service 不可用，请先启动 NX 上的定位进程"));
        return;
    }

    auto request = std::make_shared<robots_dog_msgs::srv::LocalizationState::Request>();
    request->data = state;
    QPointer<SlamController> guard(this);
    m_ros->localizationStateClient->async_send_request(
        request,
        [guard](rclcpp::Client<robots_dog_msgs::srv::LocalizationState>::SharedFuture future) {
            if (!guard)
                return;
            const auto response = future.get();
            QMetaObject::invokeMethod(guard.data(),
                                      [guard, response] {
                                          if (guard)
                                              guard->finishCommand(response->success,
                                                                   QString::fromStdString(response->message));
                                      },
                                      Qt::QueuedConnection);
        });
}

void SlamController::startLocalization()
{
    callLocalizationStateService(2, tr("定位进入 READY"));
}

void SlamController::stopLocalization()
{
    callLocalizationStateService(4, tr("停止定位状态机"));
}

void SlamController::loadMap()
{
    if (m_commandRunning)
        return;
    beginCommand(tr("加载定位地图"));
    if (!m_ros || !m_ros->loadMapClient || !m_ros->loadMapClient->service_is_ready()) {
        finishCommand(false, tr("/load_map_service 不可用，请先启动 NX 上的定位进程"));
        return;
    }
    if (!m_mapPcdPath.startsWith(QLatin1Char('/'))) {
        finishCommand(false, tr("PCD 路径必须是 NX 上的绝对路径"));
        return;
    }

    auto request = std::make_shared<robots_dog_msgs::srv::LoadMap::Request>();
    request->pcd_path = m_mapPcdPath.toStdString();
    QPointer<SlamController> guard(this);
    m_ros->loadMapClient->async_send_request(
        request,
        [guard](rclcpp::Client<robots_dog_msgs::srv::LoadMap>::SharedFuture future) {
            if (!guard)
                return;
            const auto response = future.get();
            QMetaObject::invokeMethod(guard.data(),
                                      [guard, response] {
                                          if (guard)
                                              guard->finishCommand(response->success,
                                                                   QString::fromStdString(response->message));
                                      },
                                      Qt::QueuedConnection);
        });
}
