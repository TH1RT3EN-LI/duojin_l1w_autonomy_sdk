#pragma once

#include <QByteArray>
#include <QImage>
#include <QPointF>
#include <QQuickPaintedItem>
#include <QVariantList>
#include <QVector3D>
#include <QtQml/qqmlregistration.h>

class MapViewport : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QByteArray gridData READ gridData WRITE setGridData NOTIFY mapChanged)
    Q_PROPERTY(int gridWidth READ gridWidth WRITE setGridWidth NOTIFY mapChanged)
    Q_PROPERTY(int gridHeight READ gridHeight WRITE setGridHeight NOTIFY mapChanged)
    Q_PROPERTY(double resolution READ resolution WRITE setResolution NOTIFY mapChanged)
    Q_PROPERTY(double originX READ originX WRITE setOriginX NOTIFY mapChanged)
    Q_PROPERTY(double originY READ originY WRITE setOriginY NOTIFY mapChanged)
    Q_PROPERTY(double originYaw READ originYaw WRITE setOriginYaw NOTIFY mapChanged)
    Q_PROPERTY(QVariantList mapPoints READ mapPoints WRITE setMapPoints NOTIFY geometryChanged)
    Q_PROPERTY(QVariantList liveScan READ liveScan WRITE setLiveScan NOTIFY geometryChanged)
    Q_PROPERTY(QVariantList path READ path WRITE setPath NOTIFY geometryChanged)
    Q_PROPERTY(int pointStride READ pointStride WRITE setPointStride NOTIFY geometryChanged)
    Q_PROPERTY(double robotX READ robotX WRITE setRobotX NOTIFY poseChanged)
    Q_PROPERTY(double robotY READ robotY WRITE setRobotY NOTIFY poseChanged)
    Q_PROPERTY(double robotYaw READ robotYaw WRITE setRobotYaw NOTIFY poseChanged)
    Q_PROPERTY(double robotRoll READ robotRoll WRITE setRobotRoll NOTIFY poseChanged)
    Q_PROPERTY(double robotPitch READ robotPitch WRITE setRobotPitch NOTIFY poseChanged)
    Q_PROPERTY(QVariantList robotJoints READ robotJoints WRITE setRobotJoints NOTIFY poseChanged)
    Q_PROPERTY(bool goalVisible READ goalVisible WRITE setGoalVisible NOTIFY goalChanged)
    Q_PROPERTY(double goalX READ goalX WRITE setGoalX NOTIFY goalChanged)
    Q_PROPERTY(double goalY READ goalY WRITE setGoalY NOTIFY goalChanged)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY viewChanged)
    Q_PROPERTY(double panX READ panX WRITE setPanX NOTIFY viewChanged)
    Q_PROPERTY(double panY READ panY WRITE setPanY NOTIFY viewChanged)
    Q_PROPERTY(double viewYaw READ viewYaw WRITE setViewYaw NOTIFY viewChanged)
    Q_PROPERTY(double viewPitch READ viewPitch WRITE setViewPitch NOTIFY viewChanged)
    Q_PROPERTY(bool interactionActive READ interactionActive WRITE setInteractionActive
                   NOTIFY interactionActiveChanged)

public:
    explicit MapViewport(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

    QByteArray gridData() const { return m_gridData; }
    int gridWidth() const { return m_gridWidth; }
    int gridHeight() const { return m_gridHeight; }
    double resolution() const { return m_resolution; }
    double originX() const { return m_originX; }
    double originY() const { return m_originY; }
    double originYaw() const { return m_originYaw; }
    QVariantList mapPoints() const { return m_mapPoints; }
    QVariantList liveScan() const { return m_liveScan; }
    QVariantList path() const { return m_path; }
    int pointStride() const { return m_pointStride; }
    double robotX() const { return m_robotX; }
    double robotY() const { return m_robotY; }
    double robotYaw() const { return m_robotYaw; }
    double robotRoll() const { return m_robotRoll; }
    double robotPitch() const { return m_robotPitch; }
    QVariantList robotJoints() const { return m_robotJoints; }
    bool goalVisible() const { return m_goalVisible; }
    double goalX() const { return m_goalX; }
    double goalY() const { return m_goalY; }
    double zoom() const { return m_zoom; }
    double panX() const { return m_panX; }
    double panY() const { return m_panY; }
    double viewYaw() const { return m_viewYaw; }
    double viewPitch() const { return m_viewPitch; }
    bool interactionActive() const { return m_interactionActive; }

    void setGridData(const QByteArray &value);
    void setGridWidth(int value);
    void setGridHeight(int value);
    void setResolution(double value);
    void setOriginX(double value);
    void setOriginY(double value);
    void setOriginYaw(double value);
    void setMapPoints(const QVariantList &value);
    void setLiveScan(const QVariantList &value);
    void setPath(const QVariantList &value);
    void setPointStride(int value);
    void setRobotX(double value);
    void setRobotY(double value);
    void setRobotYaw(double value);
    void setRobotRoll(double value);
    void setRobotPitch(double value);
    void setRobotJoints(const QVariantList &value);
    void setGoalVisible(bool value);
    void setGoalX(double value);
    void setGoalY(double value);
    void setZoom(double value);
    void setPanX(double value);
    void setPanY(double value);
    void setViewYaw(double value);
    void setViewPitch(double value);
    void setInteractionActive(bool value);

    Q_INVOKABLE QPointF worldAt(double viewX, double viewY) const;
    Q_INVOKABLE void resetView();

signals:
    void mapChanged();
    void geometryChanged();
    void poseChanged();
    void goalChanged();
    void viewChanged();
    void interactionActiveChanged();

private:
    void rebuildGridImage();
    void updateBounds();
    QPointF worldToView(const QPointF &world) const;
    QPointF projectPoint(const QVector3D &world) const;
    QPointF projectedOffset(const QVector3D &world) const;
    static QVector<QVector3D> decodeCloud(const QVariantList &values, int stride);
    static QVector<QPointF> decodePath(const QVariantList &values);

    QByteArray m_gridData;
    QImage m_gridImage;
    int m_gridWidth = 0;
    int m_gridHeight = 0;
    double m_resolution = 0.05;
    double m_originX = 0.0;
    double m_originY = 0.0;
    double m_originYaw = 0.0;
    QVariantList m_mapPoints;
    QVariantList m_liveScan;
    QVariantList m_path;
    int m_pointStride = 2;
    QVector<QVector3D> m_decodedMapPoints;
    QVector<QVector3D> m_decodedLiveScan;
    QVector<QPointF> m_decodedPath;
    double m_robotX = 0.0;
    double m_robotY = 0.0;
    double m_robotYaw = 0.0;
    double m_robotRoll = 0.0;
    double m_robotPitch = 0.0;
    QVariantList m_robotJoints;
    bool m_goalVisible = false;
    double m_goalX = 0.0;
    double m_goalY = 0.0;
    double m_zoom = 1.0;
    double m_panX = 0.0;
    double m_panY = 0.0;
    double m_viewYaw = 0.0;
    double m_viewPitch = 0.0;
    bool m_interactionActive = false;
    bool m_boundsDirty = true;
    QRectF m_worldBounds{-5.0, -5.0, 10.0, 10.0};
    double m_minimumZ = 0.0;
    double m_maximumZ = 0.0;
    mutable double m_viewScale = 1.0;
    mutable QVector3D m_worldCenter;
};
