#include "mapviewport.h"

#include <QDataStream>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QQuickFramebufferObject>
#include <QQuickWindow>
#include <QQuickOpenGLUtils>
#include <memory>
#include <vector>
#include <QSGRendererInterface>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QOpenGLFunctions>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QPointer>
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

struct RobotRenderSnapshot {
    QMatrix4x4 camera;
    double x = 0, y = 0, yaw = 0, roll = 0, pitch = 0;
    std::array<double, 16> joints{};
};

class RobotMeshViewport : public QQuickFramebufferObject
{
public:
    explicit RobotMeshViewport(MapViewport *parent) : QQuickFramebufferObject(parent) {
        setMirrorVertically(true);
        setVisible(false);
    }
    Renderer *createRenderer() const override;

    RobotRenderSnapshot snapshot() const {
        auto *p = static_cast<MapViewport *>(parentItem());
        p->prepareProjection();
        RobotRenderSnapshot s;
        s.x = p->m_robotX; s.y = p->m_robotY; s.yaw = p->m_robotYaw;
        s.roll = std::clamp(p->m_robotRoll, -1.2, 1.2);
        s.pitch = std::clamp(p->m_robotPitch, -1.2, 1.2);
        s.joints = {0.181722,0.775244,-2.723,0, 0.488695,0.826024,-2.722996,0,
                    0.181645,0.781057,-2.722997,0, 0.488700,0.831875,-2.722993,0};
        if (p->m_robotJoints.size() == 16) {
            for (int i = 0; i < 16; ++i) {
                double v = p->m_robotJoints[i].toDouble();
                if (std::isfinite(v) && std::abs(v) < 8) s.joints[i] = v;
            }
        }
        const double yaw = qDegreesToRadians(p->m_viewYaw);
        const double pitch = qDegreesToRadians(p->m_viewPitch);
        const double cy = std::cos(yaw), sy = std::sin(yaw);
        const double cp = std::cos(pitch), sp = std::sin(pitch);
        const double sx = 2 * p->m_viewScale / std::max(1.0, p->width());
        const double syScale = 2 * p->m_viewScale / std::max(1.0, p->height());
        const auto center = p->m_worldCenter;
        // Exact orthographic projection used by projectPoint().
        s.camera.setToIdentity();
        s.camera(0,0) = sx*cy; s.camera(0,1) = -sx*sy; s.camera(0,2) = 0;
        s.camera(0,3) = 2*p->m_panX/std::max(1.0,p->width()) - sx*(cy*center.x()-sy*center.y());
        s.camera(1,0) = syScale*cp*sy; s.camera(1,1) = syScale*cp*cy; s.camera(1,2) = syScale*sp;
        s.camera(1,3) = -2*p->m_panY/std::max(1.0,p->height()) - syScale*(cp*(sy*center.x()+cy*center.y())+sp*center.z());
        // Relative to robot position to keep depth precision independent of map extent.
        s.camera(2,0) = .1*sp*sy; s.camera(2,1) = .1*sp*cy; s.camera(2,2) = -.1*cp;
        s.camera(2,3) = -.1*sp*(sy*s.x+cy*s.y);
        return s;
    }
    void failed() {
        auto *p = static_cast<MapViewport *>(parentItem());
        if (!p) return;
        p->m_gpuRobotEnabled = false;
        setVisible(false);
        p->update();
    }
};

namespace {
struct GpuVertex { float x,y,z,nx,ny,nz; };
class RobotGpuRenderer : public QQuickFramebufferObject::Renderer, protected QOpenGLFunctions
{
    struct Part {
        QByteArray name;
        QColor color;
        std::unique_ptr<QOpenGLBuffer> buffer;
        int count = 0;
    };
    RobotRenderSnapshot state;
    QPointer<RobotMeshViewport> item;
    std::vector<Part> parts;
    std::unique_ptr<QOpenGLShaderProgram> program;
    bool initialized = false, broken = false;
public:
    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override {
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
        auto *fbo = new QOpenGLFramebufferObject(size, format);
        if (!fbo->isValid()) fail();
        return fbo;
    }
    void synchronize(QQuickFramebufferObject *source) override {
        auto *robot = static_cast<RobotMeshViewport *>(source);
        item = robot;
        if (broken) {
            QMetaObject::invokeMethod(robot, [p=item] { if (p) p->failed(); }, Qt::QueuedConnection);
            return;
        }
        state = robot->snapshot();
    }
    void render() override {
        QQuickOpenGLUtils::resetOpenGLState();
        initializeOpenGLFunctions();
        if (!initialized && !broken) init();
        // resetOpenGLState also unbinds the framebuffer. Restore our target
        // before clearing or drawing; framebuffer 0 belongs to the window.
        if (!framebufferObject() || !framebufferObject()->bind()) {
            fail();
            QQuickOpenGLUtils::resetOpenGLState();
            return;
        }
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glClearDepthf(1.0f);
        glDepthRangef(0.0f, 1.0f);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glViewport(0, 0, framebufferObject()->width(), framebufferObject()->height());
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        if (broken) {
            QQuickOpenGLUtils::resetOpenGLState();
            return;
        }
        program->bind();
        const auto rotateX = [](QVector3D p, double a) {
            return QVector3D(p.x(), std::cos(a)*p.y()-std::sin(a)*p.z(), std::sin(a)*p.y()+std::cos(a)*p.z());
        };
        const auto rotateY = [](QVector3D p, double a) {
            return QVector3D(std::cos(a)*p.x()+std::sin(a)*p.z(), p.y(), -std::sin(a)*p.x()+std::cos(a)*p.z());
        };
        const auto rotateBody = [&](QVector3D p) {
            p=rotateX(p,state.roll); p=rotateY(p,state.pitch);
            return QVector3D(std::cos(state.yaw)*p.x()-std::sin(state.yaw)*p.y(),
                             std::sin(state.yaw)*p.x()+std::cos(state.yaw)*p.y(),p.z());
        };
        constexpr std::array<double,4> bx={.17449,.17449,-.17449,-.17449};
        constexpr std::array<double,4> by={-.062,.062,-.062,.062};
        constexpr std::array<double,4> hy={-.097399,.097412,-.0974,.097412};
        constexpr std::array<double,4> wy={-.0425,.0425,-.0425,.0425};
        double lowest = std::numeric_limits<double>::max();
        for (int i=0;i<4;++i) {
            auto a=state.joints[i*4], h=state.joints[i*4+1], k=state.joints[i*4+2];
            QVector3D wheel = QVector3D(bx[i],by[i],0) + rotateX(QVector3D(0,hy[i],0),a)
                + rotateX(rotateY(QVector3D(0,0,-.2),h),a)
                + rotateX(rotateY(QVector3D(0,0,-.218999),h+k),a)
                + rotateX(QVector3D(0,wy[i],0),a);
            lowest = std::min(lowest, double(rotateBody(wheel).z())-.07993);
        }
        QMatrix4x4 body;
        body.translate(state.x,state.y,-lowest);
        body.rotate(qRadiansToDegrees(state.yaw),0,0,1);
        body.rotate(qRadiansToDegrees(state.pitch),0,1,0);
        body.rotate(qRadiansToDegrees(state.roll),1,0,0);
        for (auto &part : parts) {
            QMatrix4x4 model=body;
            int leg=-1;
            if (part.name.startsWith("FAR_")) leg=0;
            else if (part.name.startsWith("FBL_")) leg=1;
            else if (part.name.startsWith("RAR_")) leg=2;
            else if (part.name.startsWith("RBL_")) leg=3;
            if (leg>=0) {
                const int o=leg*4;
                model.translate(bx[leg],by[leg],0);
                model.rotate(qRadiansToDegrees(state.joints[o]),1,0,0);
                if (part.name.contains("HIP_LINK") || part.name.contains("KNEE_LINK") || part.name.contains("FOOT_LINK")) {
                    model.translate(0,hy[leg],0); model.rotate(qRadiansToDegrees(state.joints[o+1]),0,1,0);
                }
                if (part.name.contains("KNEE_LINK") || part.name.contains("FOOT_LINK")) {
                    model.translate(0,0,-.2); model.rotate(qRadiansToDegrees(state.joints[o+2]),0,1,0);
                }
                if (part.name.contains("FOOT_LINK")) {
                    model.translate(0,0,-.218999); model.rotate(qRadiansToDegrees(state.joints[o+3]),0,1,0);
                }
            }
            program->setUniformValue("mvp", state.camera * model);
            program->setUniformValue("model", model);
            program->setUniformValue("color", QVector4D(part.color.redF(),part.color.greenF(),part.color.blueF(),part.color.alphaF()));
            part.buffer->bind();
            program->enableAttributeArray(0); program->enableAttributeArray(1);
            program->setAttributeBuffer(0, GL_FLOAT, offsetof(GpuVertex,x), 3, sizeof(GpuVertex));
            program->setAttributeBuffer(1, GL_FLOAT, offsetof(GpuVertex,nx), 3, sizeof(GpuVertex));
            glDrawArrays(GL_TRIANGLES,0,part.count);
            part.buffer->release();
        }
        program->disableAttributeArray(0); program->disableAttributeArray(1);
        program->release();
        glDisable(GL_DEPTH_TEST);
        QQuickOpenGLUtils::resetOpenGLState();
    }
private:
    void init() {
        initialized=true;
        initializeOpenGLFunctions();
        program=std::make_unique<QOpenGLShaderProgram>();
        const char *vertex = R"(
            attribute highp vec3 position;
            attribute highp vec3 normal;
            uniform highp mat4 mvp;
            uniform highp mat4 model;
            varying highp vec3 worldNormal;
            void main() { gl_Position=mvp*vec4(position,1.0); worldNormal=vec3(model*vec4(normal,0.0)); }
        )";
        const char *fragment = R"(
            varying highp vec3 worldNormal;
            uniform lowp vec4 color;
            void main() {
                highp vec3 n=normalize(worldNormal);
                highp float light=.48+.52*abs(dot(n,normalize(vec3(.32,-.44,.84))));
                gl_FragColor=vec4(color.rgb*light,color.a);
            }
        )";
        if (!program->addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)
            || !program->addShaderFromSourceCode(QOpenGLShader::Fragment,fragment)) { fail(); return; }
        program->bindAttributeLocation("position",0); program->bindAttributeLocation("normal",1);
        if (!program->link()) { fail(); return; }
        for (const auto &source : pawMeshParts()) {
            std::vector<GpuVertex> vertices;
            vertices.reserve(source.triangles.size()*3);
            for (const auto &t : source.triangles) {
                const auto &a=source.vertices[t[0]], &b=source.vertices[t[1]], &c=source.vertices[t[2]];
                QVector3D n=QVector3D::crossProduct(b-a,c-a).normalized();
                for (const auto &v : {a,b,c}) vertices.push_back({v.x(),v.y(),v.z(),n.x(),n.y(),n.z()});
            }
            Part part; part.name=source.name; part.color=source.color; part.count=vertices.size();
            part.buffer=std::make_unique<QOpenGLBuffer>(QOpenGLBuffer::VertexBuffer);
            if (!part.buffer->create() || !part.buffer->bind()) { fail(); return; }
            part.buffer->allocate(vertices.data(), int(vertices.size()*sizeof(GpuVertex)));
            part.buffer->release(); parts.push_back(std::move(part));
        }
        if (parts.empty()) { fail(); return; }
        qInfo("DPilot: OpenGL depth-buffered robot renderer active");
    }
    void fail() {
        broken=true;
        qWarning() << "DPilot: robot GPU renderer failed; using painter fallback:"
                   << (program ? program->log() : QStringLiteral("framebuffer initialization failed"));
        if (item) QMetaObject::invokeMethod(item, [p=item] { if (p) p->failed(); }, Qt::QueuedConnection);
    }
};
} // namespace

QQuickFramebufferObject::Renderer *RobotMeshViewport::createRenderer() const
{
    return new RobotGpuRenderer;
}

MapViewport::MapViewport(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    setOpaquePainting(true);
    setRenderTarget(QQuickPaintedItem::FramebufferObject);
    setPerformanceHint(QQuickPaintedItem::FastFBOResizing, true);
    m_robotMeshViewport = new RobotMeshViewport(this);
    m_robotMeshViewport->setSize(size());
    connect(this, &QQuickItem::widthChanged, this, [this] { m_robotMeshViewport->setSize(size()); });
    connect(this, &QQuickItem::heightChanged, this, [this] { m_robotMeshViewport->setSize(size()); });
    const auto updateRobot = [this] { m_robotMeshViewport->update(); };
    connect(this, &MapViewport::mapChanged, this, updateRobot);
    connect(this, &MapViewport::geometryChanged, this, updateRobot);
    connect(this, &MapViewport::poseChanged, this, updateRobot);
    connect(this, &MapViewport::goalChanged, this, updateRobot);
    connect(this, &MapViewport::viewChanged, this, updateRobot);
    const auto attachWindow = [this](QQuickWindow *w) {
        if (!w) {
            m_gpuRobotEnabled = false;
            m_robotMeshViewport->setVisible(false);
            return;
        }
        connect(w, &QQuickWindow::sceneGraphInitialized, this, [this, w] {
            if (window() != w) return;
            m_gpuRobotEnabled = w->rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL;
            m_robotMeshViewport->setVisible(m_gpuRobotEnabled);
            update();
        }, Qt::QueuedConnection);
        connect(w, &QQuickWindow::sceneGraphInvalidated, this, [this, w] {
            if (window() != w) return;
            m_gpuRobotEnabled = false;
            m_robotMeshViewport->setVisible(false);
            update();
        }, Qt::QueuedConnection);
        if (w->isSceneGraphInitialized()) {
            m_gpuRobotEnabled = w->rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL;
            m_robotMeshViewport->setVisible(m_gpuRobotEnabled);
        }
    };
    connect(this, &QQuickItem::windowChanged, this, attachWindow);
    if (window()) attachWindow(window());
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

void MapViewport::prepareProjection()
{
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

}

void MapViewport::paint(QPainter *painter)
{
    painter->fillRect(boundingRect(), m_mapBackground);
    prepareProjection();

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
            QColor gridColor = m_mapGrid;
            gridColor.setAlphaF(gridColor.alphaF() * (major ? 38.0 : 18.0) / 255.0);
            painter->setPen(QPen(gridColor, 1.0));
            const double x = index * gridStep;
            painter->drawLine(worldToView(QPointF(x, m_worldBounds.top())),
                              worldToView(QPointF(x, m_worldBounds.bottom())));
        }
        for (int index = firstGridY; index <= lastGridY; ++index) {
            const bool major = std::abs(index) % 5 == 0;
            QColor gridColor = m_mapGrid;
            gridColor.setAlphaF(gridColor.alphaF() * (major ? 38.0 : 18.0) / 255.0);
            painter->setPen(QPen(gridColor, 1.0));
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
    drawPoints(mapScreenPoints, m_mapPoint, 2.2);
    drawPoints(liveScreenPoints, m_mapScan, 3.0);

    if (m_decodedPath.size() > 1) {
        QPainterPath path;
        path.moveTo(worldToView(m_decodedPath.front()));
        for (qsizetype index = 1; index < m_decodedPath.size(); ++index)
            path.lineTo(worldToView(m_decodedPath[index]));
        painter->setPen(QPen(m_mapPath, 2.5, Qt::SolidLine,
                             Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
    }

    if (m_goalVisible) {
        const QPointF goal = worldToView(QPointF(m_goalX, m_goalY));
        painter->setPen(QPen(m_mapGoal, 3.0));
        QColor goalFill = m_mapGoal;
        goalFill.setAlphaF(goalFill.alphaF() * 0.2);
        painter->setBrush(goalFill);
        painter->drawEllipse(goal, 10.0, 10.0);
        painter->drawLine(goal + QPointF(-14, 0), goal + QPointF(14, 0));
        painter->drawLine(goal + QPointF(0, -14), goal + QPointF(0, 14));
    }

    // The software fallback and GPU layer use the same map projection and
    // articulated pose. Keep the contact shadow in the painted map layer.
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

    if (m_gpuRobotEnabled) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(robotPrimitives.front().fill);
        painter->drawPolygon(robotPrimitives.front().points);
        return;
    }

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
                row[x] = qPremultiply(m_mapGridUnknown.rgba());
            else if (value >= 65)
                row[x] = qPremultiply(m_mapGridOccupied.rgba());
            else
                row[x] = qPremultiply(m_mapGridFree.rgba());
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

#define PALETTE_SETTER(Name, Member, Refresh) \
    void MapViewport::set##Name(const QColor &value) { \
        if (Member == value) return; \
        Member = value; emit paletteChanged(); Refresh; \
    }
PALETTE_SETTER(MapBackground, m_mapBackground, update())
PALETTE_SETTER(MapGrid, m_mapGrid, update())
PALETTE_SETTER(MapPoint, m_mapPoint, update())
PALETTE_SETTER(MapScan, m_mapScan, update())
PALETTE_SETTER(MapPath, m_mapPath, update())
PALETTE_SETTER(MapGoal, m_mapGoal, update())
PALETTE_SETTER(MapGridUnknown, m_mapGridUnknown, rebuildGridImage())
PALETTE_SETTER(MapGridOccupied, m_mapGridOccupied, rebuildGridImage())
PALETTE_SETTER(MapGridFree, m_mapGridFree, rebuildGridImage())

#undef PALETTE_SETTER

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
