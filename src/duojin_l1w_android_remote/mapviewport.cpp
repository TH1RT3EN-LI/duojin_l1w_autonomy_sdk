#include "mapviewport.h"

#include <QDataStream>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {

struct PawMeshPart {
    QByteArray name;
    QColor color;
    QVector<QVector3D> vertices;
    QVector<std::array<quint32, 3>> triangles;
};

const QVector<PawMeshPart> &pawMeshParts()
{
    static const QVector<PawMeshPart> parts = [] {
        QVector<PawMeshPart> loaded;
        QFile file(QStringLiteral(
            ":/qt/qml/DuoJin/L1W/Remote/qml/assets/l1w/paw_l1w_mobile.pmesh"));
        if (!file.open(QIODevice::ReadOnly) || file.read(8) != QByteArrayLiteral("PAWMESH1"))
            return loaded;
        QDataStream stream(&file);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
        quint32 partCount = 0;
        stream >> partCount;
        if (partCount == 0 || partCount > 64)
            return QVector<PawMeshPart>();
        loaded.reserve(partCount);
        for (quint32 partIndex = 0; partIndex < partCount; ++partIndex) {
            quint16 nameLength = 0;
            stream >> nameLength;
            if (nameLength == 0 || nameLength > 96)
                return QVector<PawMeshPart>();
            PawMeshPart part;
            part.name = file.read(nameLength);
            quint8 red = 0;
            quint8 green = 0;
            quint8 blue = 0;
            quint8 alpha = 0;
            quint32 vertexCount = 0;
            quint32 triangleCount = 0;
            stream >> red >> green >> blue >> alpha >> vertexCount >> triangleCount;
            if (vertexCount == 0 || vertexCount > 100'000
                || triangleCount == 0 || triangleCount > 150'000) {
                return QVector<PawMeshPart>();
            }
            part.color = QColor(red, green, blue, alpha);
            part.vertices.reserve(vertexCount);
            for (quint32 vertexIndex = 0; vertexIndex < vertexCount; ++vertexIndex) {
                float x = 0.0F;
                float y = 0.0F;
                float z = 0.0F;
                stream >> x >> y >> z;
                part.vertices.push_back(QVector3D(x, y, z));
            }
            part.triangles.reserve(triangleCount);
            for (quint32 triangleIndex = 0; triangleIndex < triangleCount;
                 ++triangleIndex) {
                std::array<quint32, 3> triangle{};
                stream >> triangle[0] >> triangle[1] >> triangle[2];
                if (triangle[0] >= vertexCount || triangle[1] >= vertexCount
                    || triangle[2] >= vertexCount) {
                    return QVector<PawMeshPart>();
                }
                part.triangles.push_back(triangle);
            }
            loaded.push_back(std::move(part));
        }
        return loaded;
    }();
    return parts;
}

} // namespace

MapViewport::MapViewport(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    setOpaquePainting(true);
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
    setPerformanceHint(QQuickPaintedItem::FastFBOResizing, true);
}

QVector<QVector3D> MapViewport::decodeCloud(const QVariantList &values, int stride)
{
    stride = std::clamp(stride, 2, 3);
    QVector<QVector3D> output;
    output.reserve(values.size() / stride);
    for (qsizetype index = 0; index + stride - 1 < values.size(); index += stride) {
        const double x = values[index].toDouble();
        const double y = values[index + 1].toDouble();
        const double z = stride == 3 ? values[index + 2].toDouble() : 0.0;
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z))
            output.push_back(QVector3D(x, y, z));
    }
    return output;
}

QVector<QPointF> MapViewport::decodePath(const QVariantList &values)
{
    QVector<QPointF> output;
    output.reserve(values.size() / 2);
    for (qsizetype index = 0; index + 1 < values.size(); index += 2) {
        const double x = values[index].toDouble();
        const double y = values[index + 1].toDouble();
        if (std::isfinite(x) && std::isfinite(y))
            output.push_back(QPointF(x, y));
    }
    return output;
}

void MapViewport::paint(QPainter *painter)
{
    painter->fillRect(boundingRect(), QColor("#09121B"));
    if (m_boundsDirty)
        updateBounds();
    const double availableWidth = std::max(1.0, width() - 36.0);
    const double availableHeight = std::max(1.0, height() - 36.0);
    double minimumProjectedX = std::numeric_limits<double>::max();
    double minimumProjectedY = std::numeric_limits<double>::max();
    double maximumProjectedX = std::numeric_limits<double>::lowest();
    double maximumProjectedY = std::numeric_limits<double>::lowest();
    for (const double x : {m_worldBounds.left(), m_worldBounds.right()}) {
        for (const double y : {m_worldBounds.top(), m_worldBounds.bottom()}) {
            for (const double z : {m_minimumZ, m_maximumZ}) {
                const QPointF projected = projectedOffset(QVector3D(x, y, z));
                minimumProjectedX = std::min(minimumProjectedX, projected.x());
                minimumProjectedY = std::min(minimumProjectedY, projected.y());
                maximumProjectedX = std::max(maximumProjectedX, projected.x());
                maximumProjectedY = std::max(maximumProjectedY, projected.y());
            }
        }
    }
    const double projectedWidth = std::max(0.1, maximumProjectedX - minimumProjectedX);
    const double projectedHeight = std::max(0.1, maximumProjectedY - minimumProjectedY);
    const double baseScale = std::min(availableWidth / projectedWidth,
                                      availableHeight / projectedHeight);
    m_viewScale = baseScale * m_zoom;

    painter->setRenderHint(QPainter::Antialiasing, !m_interactionActive);
    painter->setRenderHint(QPainter::SmoothPixmapTransform,
                           !m_interactionActive && !m_gridImage.isNull());

    const double rawGridStep = 60.0 / std::max(0.001, m_viewScale);
    const double gridMagnitude = std::pow(10.0, std::floor(std::log10(rawGridStep)));
    const double normalizedGridStep = rawGridStep / gridMagnitude;
    const double gridStep = (normalizedGridStep <= 1.0 ? 1.0
                             : normalizedGridStep <= 2.0 ? 2.0
                             : normalizedGridStep <= 5.0 ? 5.0 : 10.0)
                            * gridMagnitude;
    const int firstGridX = static_cast<int>(
        std::floor(m_worldBounds.left() / gridStep));
    const int lastGridX = static_cast<int>(
        std::ceil(m_worldBounds.right() / gridStep));
    const int firstGridY = static_cast<int>(
        std::floor(m_worldBounds.top() / gridStep));
    const int lastGridY = static_cast<int>(
        std::ceil(m_worldBounds.bottom() / gridStep));

    if (lastGridX - firstGridX < 200 && lastGridY - firstGridY < 200) {
        for (int index = firstGridX; index <= lastGridX; ++index) {
            const bool major = std::abs(index) % 5 == 0;
            painter->setPen(QPen(QColor(104, 137, 158, major ? 38 : 18), 1.0));
            const double x = index * gridStep;
            painter->drawLine(worldToView(QPointF(x, m_worldBounds.top())),
                              worldToView(QPointF(x, m_worldBounds.bottom())));
        }
        for (int index = firstGridY; index <= lastGridY; ++index) {
            const bool major = std::abs(index) % 5 == 0;
            painter->setPen(QPen(QColor(104, 137, 158, major ? 38 : 18), 1.0));
            const double y = index * gridStep;
            painter->drawLine(worldToView(QPointF(m_worldBounds.left(), y)),
                              worldToView(QPointF(m_worldBounds.right(), y)));
        }
    }

    if (!m_gridImage.isNull() && m_resolution > 0.0) {
        const double cosine = std::cos(m_originYaw);
        const double sine = std::sin(m_originYaw);
        const auto gridWorld = [&](double x, double y) {
            return QPointF(m_originX + cosine * x * m_resolution - sine * y * m_resolution,
                           m_originY + sine * x * m_resolution + cosine * y * m_resolution);
        };
        QPolygonF source;
        source << QPointF(0, 0) << QPointF(m_gridWidth, 0)
               << QPointF(m_gridWidth, m_gridHeight) << QPointF(0, m_gridHeight);
        QPolygonF target;
        target << worldToView(gridWorld(0, m_gridHeight))
               << worldToView(gridWorld(m_gridWidth, m_gridHeight))
               << worldToView(gridWorld(m_gridWidth, 0))
               << worldToView(gridWorld(0, 0));
        QTransform transform;
        if (QTransform::quadToQuad(source, target, transform)) {
            painter->save();
            painter->setTransform(transform);
            painter->drawImage(QPointF(0, 0), m_gridImage);
            painter->restore();
        }
    }

    const double yaw = qDegreesToRadians(m_viewYaw);
    const double pitch = qDegreesToRadians(m_viewPitch);
    const double cosineYaw = std::cos(yaw);
    const double sineYaw = std::sin(yaw);
    const double cosinePitch = std::cos(pitch);
    const double sinePitch = std::sin(pitch);
    const double viewCenterX = width() * 0.5 + m_panX;
    const double viewCenterY = height() * 0.5 + m_panY;
    const auto projectedPoints = [&](const QVector<QVector3D> &points,
                                     qsizetype pointLimit) {
        QPolygonF projected;
        const qsizetype step = pointLimit > 0 && points.size() > pointLimit
                                  ? (points.size() + pointLimit - 1) / pointLimit
                                  : 1;
        projected.reserve((points.size() + step - 1) / step);
        const QRectF visibleBounds = boundingRect().adjusted(-4, -4, 4, 4);
        for (qsizetype index = 0; index < points.size(); index += step) {
            const QVector3D &point = points[index];
            const double deltaX = point.x() - m_worldCenter.x();
            const double deltaY = point.y() - m_worldCenter.y();
            const double deltaZ = point.z() - m_worldCenter.z();
            const double rotatedX = cosineYaw * deltaX - sineYaw * deltaY;
            const double rotatedY = sineYaw * deltaX + cosineYaw * deltaY;
            const QPointF viewPoint(
                viewCenterX + rotatedX * m_viewScale,
                viewCenterY - (rotatedY * cosinePitch + deltaZ * sinePitch)
                                  * m_viewScale);
            if (visibleBounds.contains(viewPoint))
                projected.push_back(viewPoint);
        }
        return projected;
    };
    const auto drawPoints = [&](const QPolygonF &points, const QColor &color,
                                double diameter) {
        if (points.isEmpty())
            return;
        painter->setPen(QPen(color, diameter, Qt::SolidLine, Qt::FlatCap));
        painter->setBrush(Qt::NoBrush);
        painter->drawPoints(points);
    };
    const QPolygonF mapScreenPoints = projectedPoints(
        m_decodedMapPoints, m_interactionActive ? 1200 : 0);
    const QPolygonF liveScreenPoints = projectedPoints(
        m_decodedLiveScan, m_interactionActive ? 450 : 0);
    drawPoints(mapScreenPoints, QColor(126, 149, 166, 205), 2.2);
    drawPoints(liveScreenPoints, QColor("#63F4DF"), 3.0);

    if (m_decodedPath.size() > 1) {
        QPainterPath path;
        path.moveTo(worldToView(m_decodedPath.front()));
        for (qsizetype index = 1; index < m_decodedPath.size(); ++index)
            path.lineTo(worldToView(m_decodedPath[index]));
        painter->setPen(QPen(QColor("#4AA3FF"), 2.5, Qt::SolidLine,
                             Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
    }

    if (m_goalVisible) {
        const QPointF goal = worldToView(QPointF(m_goalX, m_goalY));
        painter->setPen(QPen(QColor("#FFB454"), 3.0));
        painter->setBrush(QColor("#33FFB454"));
        painter->drawEllipse(goal, 10.0, 10.0);
        painter->drawLine(goal + QPointF(-14, 0), goal + QPointF(14, 0));
        painter->drawLine(goal + QPointF(0, -14), goal + QPointF(0, 14));
    }

    // The robot uses the exact cloud projection, avoiding drift and a second
    // Android 3D render pass while still showing its articulated 3D pose.
    struct Primitive {
        double depth = 0.0;
        QPolygonF points;
        QColor fill;
        QColor stroke;
        double width = 1.0;
        bool line = false;
    };
    QVector<Primitive> robotPrimitives;
    const double bodyRoll = std::clamp(m_robotRoll, -1.2, 1.2);
    const double bodyPitch = std::clamp(m_robotPitch, -1.2, 1.2);
    const double cr = std::cos(bodyRoll);
    const double sr = std::sin(bodyRoll);
    const double cp = std::cos(bodyPitch);
    const double sp = std::sin(bodyPitch);
    const double cy = std::cos(m_robotYaw);
    const double sy = std::sin(m_robotYaw);
    const auto rotateBody = [&](const QVector3D &point) {
        const QVector3D rolled(point.x(), cr * point.y() - sr * point.z(),
                               sr * point.y() + cr * point.z());
        const QVector3D pitched(cp * rolled.x() + sp * rolled.z(), rolled.y(),
                                -sp * rolled.x() + cp * rolled.z());
        return QVector3D(cy * pitched.x() - sy * pitched.y(),
                         sy * pitched.x() + cy * pitched.y(), pitched.z());
    };
    const auto rotateX = [](const QVector3D &point, double angle) {
        const double cosine = std::cos(angle);
        const double sine = std::sin(angle);
        return QVector3D(point.x(), cosine * point.y() - sine * point.z(),
                         sine * point.y() + cosine * point.z());
    };
    const auto rotateY = [](const QVector3D &point, double angle) {
        const double cosine = std::cos(angle);
        const double sine = std::sin(angle);
        return QVector3D(cosine * point.x() + sine * point.z(), point.y(),
                         -sine * point.x() + cosine * point.z());
    };
    const auto viewDepth = [&](const QVector3D &point) {
        const double deltaX = point.x() - m_worldCenter.x();
        const double deltaY = point.y() - m_worldCenter.y();
        const double deltaZ = point.z() - m_worldCenter.z();
        const double rotatedY = sineYaw * deltaX + cosineYaw * deltaY;
        return rotatedY * sinePitch - deltaZ * cosinePitch;
    };

    constexpr std::array<double, 16> standPose = {
        0.181722, 0.775244, -2.723000, 0.0,
        0.488695, 0.826024, -2.722996, 0.0,
        0.181645, 0.781057, -2.722997, 0.0,
        0.488700, 0.831875, -2.722993, 0.0
    };
    std::array<double, 16> joints = standPose;
    if (m_robotJoints.size() == 16) {
        for (qsizetype index = 0; index < m_robotJoints.size(); ++index) {
            const double value = m_robotJoints[index].toDouble();
            if (std::isfinite(value) && std::abs(value) < 8.0)
                joints[static_cast<std::size_t>(index)] = value;
        }
    }

    struct LegGeometry {
        QVector3D abad;
        QVector3D hip;
        QVector3D knee;
        QVector3D wheel;
    };
    constexpr std::array<double, 4> bodyX = {0.17449, 0.17449, -0.17449, -0.17449};
    constexpr std::array<double, 4> bodyY = {-0.062, 0.062, -0.062, 0.062};
    constexpr std::array<double, 4> hipY = {-0.097399, 0.097412, -0.0974, 0.097412};
    constexpr std::array<double, 4> wheelY = {-0.0425, 0.0425, -0.0425, 0.0425};
    std::array<LegGeometry, 4> legs;
    double lowestTread = std::numeric_limits<double>::max();
    for (std::size_t leg = 0; leg < legs.size(); ++leg) {
        const double abadAngle = joints[leg * 4];
        const double hipAngle = joints[leg * 4 + 1];
        const double kneeAngle = joints[leg * 4 + 2];
        legs[leg].abad = QVector3D(bodyX[leg], bodyY[leg], 0.0);
        legs[leg].hip = legs[leg].abad
                        + rotateX(QVector3D(0.0, hipY[leg], 0.0), abadAngle);
        legs[leg].knee = legs[leg].hip
                         + rotateX(rotateY(QVector3D(0.0, 0.0, -0.2), hipAngle),
                                   abadAngle);
        legs[leg].wheel = legs[leg].knee
                          + rotateX(rotateY(QVector3D(0.0, 0.0, -0.218999),
                                            hipAngle + kneeAngle), abadAngle)
                          + rotateX(QVector3D(0.0, wheelY[leg], 0.0), abadAngle);
        lowestTread = std::min(lowestTread,
                               static_cast<double>(rotateBody(legs[leg].wheel).z())
                                   - 0.07993);
    }
    const double bodyLift = -lowestTread;
    const auto toWorld = [&](const QVector3D &local) {
        const QVector3D rotated = rotateBody(local);
        return QVector3D(m_robotX + rotated.x(), m_robotY + rotated.y(),
                         bodyLift + rotated.z());
    };

    Primitive shadow;
    shadow.depth = viewDepth(QVector3D(m_robotX, m_robotY, 0.002));
    for (int index = 0; index < 20; ++index) {
        const double angle = index * 2.0 * M_PI / 20.0;
        shadow.points << projectPoint(QVector3D(m_robotX + std::cos(angle) * 0.29,
                                                m_robotY + std::sin(angle) * 0.16,
                                                0.002));
    }
    shadow.fill = QColor(0, 0, 0, 70);
    robotPrimitives.push_back(std::move(shadow));

    const auto articulatedPoint = [&](const QByteArray &name, QVector3D point) {
        int leg = -1;
        if (name.startsWith("FAR_")) leg = 0;
        else if (name.startsWith("FBL_")) leg = 1;
        else if (name.startsWith("RAR_")) leg = 2;
        else if (name.startsWith("RBL_")) leg = 3;
        if (leg < 0)
            return point;
        const std::size_t offset = static_cast<std::size_t>(leg) * 4;
        if (name.contains("FOOT_LINK")) {
            point = rotateY(point, joints[offset + 3]);
            point += QVector3D(0.0, 0.0, -0.218999);
        }
        if (name.contains("FOOT_LINK") || name.contains("KNEE_LINK")) {
            point = rotateY(point, joints[offset + 2]);
            point += QVector3D(0.0, 0.0, -0.2);
        }
        if (name.contains("FOOT_LINK") || name.contains("KNEE_LINK")
            || name.contains("HIP_LINK")) {
            point = rotateY(point, joints[offset + 1]);
            point += QVector3D(0.0, hipY[static_cast<std::size_t>(leg)], 0.0);
        }
        point = rotateX(point, joints[offset]);
        point += QVector3D(bodyX[static_cast<std::size_t>(leg)],
                           bodyY[static_cast<std::size_t>(leg)], 0.0);
        return point;
    };
    const QVector3D lightDirection = QVector3D(0.32F, -0.44F, 0.84F).normalized();
    const QVector3D viewDepthAxis(sineYaw * sinePitch,
                                  cosineYaw * sinePitch,
                                  -cosinePitch);
    const int triangleStep = m_interactionActive ? 3 : 1;
    for (const PawMeshPart &part : pawMeshParts()) {
        QVector<QVector3D> worldVertices;
        QVector<QPointF> screenVertices;
        worldVertices.reserve(part.vertices.size());
        screenVertices.reserve(part.vertices.size());
        for (const QVector3D &vertex : part.vertices) {
            const QVector3D world = toWorld(articulatedPoint(part.name, vertex));
            worldVertices.push_back(world);
            screenVertices.push_back(projectPoint(world));
        }
        for (qsizetype triangleIndex = 0; triangleIndex < part.triangles.size();
             triangleIndex += triangleStep) {
            const auto &indices = part.triangles[triangleIndex];
            const QVector3D &a = worldVertices[indices[0]];
            const QVector3D &b = worldVertices[indices[1]];
            const QVector3D &c = worldVertices[indices[2]];
            QVector3D normal = QVector3D::crossProduct(b - a, c - a);
            if (normal.lengthSquared() < 1.0e-10F)
                continue;
            normal.normalize();
            // STL normals face outwards. Keep only surfaces facing the camera;
            // drawing the closed mesh's back and internal faces with a painter
            // algorithm produces the characteristic "shattered" appearance.
            if (QVector3D::dotProduct(normal, viewDepthAxis) >= -0.015F)
                continue;
            const double light = 0.48 + 0.52
                                 * std::abs(QVector3D::dotProduct(normal,
                                                                 lightDirection));
            QColor shaded = part.color;
            shaded.setRedF(std::clamp(shaded.redF() * light, 0.0, 1.0));
            shaded.setGreenF(std::clamp(shaded.greenF() * light, 0.0, 1.0));
            shaded.setBlueF(std::clamp(shaded.blueF() * light, 0.0, 1.0));
            Primitive primitive;
            primitive.depth = (viewDepth(a) + viewDepth(b) + viewDepth(c)) / 3.0;
            primitive.points << screenVertices[indices[0]]
                             << screenVertices[indices[1]]
                             << screenVertices[indices[2]];
            primitive.fill = shaded;
            robotPrimitives.push_back(std::move(primitive));
        }
    }

    std::sort(robotPrimitives.begin(), robotPrimitives.end(),
              [](const Primitive &left, const Primitive &right) {
                  return left.depth > right.depth;
              });
    painter->setRenderHint(QPainter::Antialiasing, !m_interactionActive);
    for (const Primitive &primitive : std::as_const(robotPrimitives)) {
        if (primitive.line) {
            painter->setPen(QPen(primitive.stroke, primitive.width, Qt::SolidLine,
                                 Qt::RoundCap, Qt::RoundJoin));
            painter->setBrush(Qt::NoBrush);
            painter->drawLine(primitive.points[0], primitive.points[1]);
        } else {
            painter->setPen(primitive.stroke.isValid()
                                ? QPen(primitive.stroke, primitive.width)
                                : QPen(Qt::NoPen));
            painter->setBrush(primitive.fill);
            painter->drawPolygon(primitive.points);
        }
    }
}

void MapViewport::rebuildGridImage()
{
    if (m_gridWidth <= 0 || m_gridHeight <= 0
        || m_gridData.size() != m_gridWidth * m_gridHeight) {
        m_gridImage = QImage();
        update();
        return;
    }
    m_gridImage = QImage(m_gridWidth, m_gridHeight, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < m_gridHeight; ++y) {
        auto *row = reinterpret_cast<QRgb *>(m_gridImage.scanLine(y));
        for (int x = 0; x < m_gridWidth; ++x) {
            const quint8 value = static_cast<quint8>(m_gridData.at(y * m_gridWidth + x));
            if (value == 255)
                row[x] = qRgba(13, 23, 33, 205);
            else if (value >= 65)
                row[x] = qRgba(111, 129, 145, 255);
            else
                row[x] = qRgba(35, 49, 62, 210);
        }
    }
    update();
}

void MapViewport::updateBounds()
{
    m_boundsDirty = false;
    double minimumX = std::numeric_limits<double>::max();
    double minimumY = std::numeric_limits<double>::max();
    double minimumZ = std::numeric_limits<double>::max();
    double maximumX = std::numeric_limits<double>::lowest();
    double maximumY = std::numeric_limits<double>::lowest();
    double maximumZ = std::numeric_limits<double>::lowest();
    const auto include = [&](const QVector3D &point) {
        minimumX = std::min(minimumX, static_cast<double>(point.x()));
        minimumY = std::min(minimumY, static_cast<double>(point.y()));
        minimumZ = std::min(minimumZ, static_cast<double>(point.z()));
        maximumX = std::max(maximumX, static_cast<double>(point.x()));
        maximumY = std::max(maximumY, static_cast<double>(point.y()));
        maximumZ = std::max(maximumZ, static_cast<double>(point.z()));
    };
    for (const QVector3D &point : m_decodedMapPoints)
        include(point);
    for (const QVector3D &point : m_decodedLiveScan)
        include(point);
    for (const QPointF &point : m_decodedPath)
        include(QVector3D(point.x(), point.y(), 0.0));
    if (m_gridWidth > 0 && m_gridHeight > 0 && m_resolution > 0.0) {
        const double cosine = std::cos(m_originYaw);
        const double sine = std::sin(m_originYaw);
        for (const QPointF &corner : {QPointF(0, 0), QPointF(m_gridWidth, 0),
                                     QPointF(m_gridWidth, m_gridHeight),
                                     QPointF(0, m_gridHeight)}) {
            include(QVector3D(m_originX + cosine * corner.x() * m_resolution
                                 - sine * corner.y() * m_resolution,
                              m_originY + sine * corner.x() * m_resolution
                                 + cosine * corner.y() * m_resolution,
                              0.0));
        }
    }
    include(QVector3D(m_robotX, m_robotY, 0.0));
    if (m_goalVisible)
        include(QVector3D(m_goalX, m_goalY, 0.0));
    if (minimumX > maximumX || minimumY > maximumY) {
        m_worldBounds = QRectF(-5.0, -5.0, 10.0, 10.0);
        m_minimumZ = 0.0;
        m_maximumZ = 0.0;
        m_worldCenter = QVector3D(0.0, 0.0, 0.0);
        return;
    }
    const double spanX = std::max(2.0, maximumX - minimumX);
    const double spanY = std::max(2.0, maximumY - minimumY);
    const double centerX = (minimumX + maximumX) * 0.5;
    const double centerY = (minimumY + maximumY) * 0.5;
    m_worldBounds = QRectF(centerX - spanX * 0.58, centerY - spanY * 0.58,
                           spanX * 1.16, spanY * 1.16);
    const double spanZ = maximumZ - minimumZ;
    m_minimumZ = minimumZ - spanZ * 0.04;
    m_maximumZ = maximumZ + spanZ * 0.04;
    m_worldCenter = QVector3D(m_worldBounds.center().x(), m_worldBounds.center().y(),
                              (m_minimumZ + m_maximumZ) * 0.5);
}

QPointF MapViewport::worldToView(const QPointF &world) const
{
    return projectPoint(QVector3D(world.x(), world.y(), 0.0));
}

QPointF MapViewport::projectedOffset(const QVector3D &world) const
{
    const double yaw = qDegreesToRadians(m_viewYaw);
    const double pitch = qDegreesToRadians(m_viewPitch);
    const double deltaX = world.x() - m_worldCenter.x();
    const double deltaY = world.y() - m_worldCenter.y();
    const double deltaZ = world.z() - m_worldCenter.z();
    const double rotatedX = std::cos(yaw) * deltaX - std::sin(yaw) * deltaY;
    const double rotatedY = std::sin(yaw) * deltaX + std::cos(yaw) * deltaY;
    return QPointF(rotatedX,
                   -(rotatedY * std::cos(pitch) + deltaZ * std::sin(pitch)));
}

QPointF MapViewport::projectPoint(const QVector3D &world) const
{
    const QPointF projected = projectedOffset(world);
    return QPointF(width() * 0.5 + m_panX + projected.x() * m_viewScale,
                   height() * 0.5 + m_panY + projected.y() * m_viewScale);
}

QPointF MapViewport::worldAt(double viewX, double viewY) const
{
    if (m_viewScale <= 0.0)
        return QPointF(m_worldCenter.x(), m_worldCenter.y());
    const double yaw = qDegreesToRadians(m_viewYaw);
    const double pitch = qDegreesToRadians(m_viewPitch);
    const double rotatedX = (viewX - width() * 0.5 - m_panX) / m_viewScale;
    const double projectedY = -(viewY - height() * 0.5 - m_panY) / m_viewScale;
    const double deltaZ = -m_worldCenter.z();
    const double rotatedY = (projectedY - deltaZ * std::sin(pitch))
                            / std::max(0.05, std::cos(pitch));
    const double deltaX = std::cos(yaw) * rotatedX + std::sin(yaw) * rotatedY;
    const double deltaY = -std::sin(yaw) * rotatedX + std::cos(yaw) * rotatedY;
    return QPointF(m_worldCenter.x() + deltaX, m_worldCenter.y() + deltaY);
}

void MapViewport::resetView()
{
    m_zoom = 1.0;
    m_panX = 0.0;
    m_panY = 0.0;
    emit viewChanged();
    update();
}

#define SIMPLE_SETTER(Name, Type, Member, Signal) \
    void MapViewport::set##Name(Type value) { \
        if (Member == value) return; \
        Member = value; emit Signal(); update(); \
    }
#define BOUNDS_SETTER(Name, Type, Member, Signal) \
    void MapViewport::set##Name(Type value) { \
        if (Member == value) return; \
        Member = value; m_boundsDirty = true; emit Signal(); update(); \
    }

void MapViewport::setGridData(const QByteArray &value)
{
    if (m_gridData == value) return;
    m_gridData = value; m_boundsDirty = true; emit mapChanged(); rebuildGridImage();
}
void MapViewport::setGridWidth(int value)
{
    if (m_gridWidth == value) return;
    m_gridWidth = std::max(0, value); m_boundsDirty = true; emit mapChanged(); rebuildGridImage();
}
void MapViewport::setGridHeight(int value)
{
    if (m_gridHeight == value) return;
    m_gridHeight = std::max(0, value); m_boundsDirty = true; emit mapChanged(); rebuildGridImage();
}
BOUNDS_SETTER(Resolution, double, m_resolution, mapChanged)
BOUNDS_SETTER(OriginX, double, m_originX, mapChanged)
BOUNDS_SETTER(OriginY, double, m_originY, mapChanged)
BOUNDS_SETTER(OriginYaw, double, m_originYaw, mapChanged)
void MapViewport::setMapPoints(const QVariantList &value)
{
    if (m_mapPoints == value) return;
    m_mapPoints = value; m_decodedMapPoints = decodeCloud(value, m_pointStride); m_boundsDirty = true; emit geometryChanged(); update();
}
void MapViewport::setLiveScan(const QVariantList &value)
{
    if (m_liveScan == value) return;
    m_liveScan = value; m_decodedLiveScan = decodeCloud(value, m_pointStride); m_boundsDirty = true; emit geometryChanged(); update();
}
void MapViewport::setPath(const QVariantList &value)
{
    if (m_path == value) return;
    m_path = value; m_decodedPath = decodePath(value); m_boundsDirty = true; emit geometryChanged(); update();
}
void MapViewport::setPointStride(int value)
{
    value = std::clamp(value, 2, 3);
    if (m_pointStride == value) return;
    m_pointStride = value;
    m_decodedMapPoints = decodeCloud(m_mapPoints, m_pointStride);
    m_decodedLiveScan = decodeCloud(m_liveScan, m_pointStride);
    m_boundsDirty = true;
    emit geometryChanged();
    update();
}
BOUNDS_SETTER(RobotX, double, m_robotX, poseChanged)
BOUNDS_SETTER(RobotY, double, m_robotY, poseChanged)
SIMPLE_SETTER(RobotYaw, double, m_robotYaw, poseChanged)
SIMPLE_SETTER(RobotRoll, double, m_robotRoll, poseChanged)
SIMPLE_SETTER(RobotPitch, double, m_robotPitch, poseChanged)
void MapViewport::setRobotJoints(const QVariantList &value)
{
    if (m_robotJoints == value) return;
    m_robotJoints = value;
    emit poseChanged();
    update();
}
BOUNDS_SETTER(GoalVisible, bool, m_goalVisible, goalChanged)
BOUNDS_SETTER(GoalX, double, m_goalX, goalChanged)
BOUNDS_SETTER(GoalY, double, m_goalY, goalChanged)
void MapViewport::setZoom(double value)
{
    value = std::clamp(value, 0.6, 8.0);
    if (qFuzzyCompare(m_zoom, value)) return;
    m_zoom = value; emit viewChanged(); update();
}
SIMPLE_SETTER(PanX, double, m_panX, viewChanged)
SIMPLE_SETTER(PanY, double, m_panY, viewChanged)
void MapViewport::setViewYaw(double value)
{
    value = std::fmod(value, 360.0);
    if (qFuzzyCompare(m_viewYaw, value)) return;
    m_viewYaw = value; emit viewChanged(); update();
}
void MapViewport::setViewPitch(double value)
{
    value = std::clamp(value, 0.0, 72.0);
    if (qFuzzyCompare(m_viewPitch, value)) return;
    m_viewPitch = value; emit viewChanged(); update();
}

void MapViewport::setInteractionActive(bool value)
{
    if (m_interactionActive == value) return;
    m_interactionActive = value;
    emit interactionActiveChanged();
    update();
}

#undef SIMPLE_SETTER
#undef BOUNDS_SETTER
