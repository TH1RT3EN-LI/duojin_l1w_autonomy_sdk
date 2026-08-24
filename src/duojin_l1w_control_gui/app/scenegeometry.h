#pragma once

#include <QByteArray>
#include <QVector3D>
#include <QtQuick3D/QQuick3DGeometry>

class SceneGeometry final : public QQuick3DGeometry
{
    Q_OBJECT
    Q_PROPERTY(int vertexCount READ vertexCount NOTIFY vertexCountChanged)

public:
    enum class Primitive {
        Points,
        LineStrip
    };

    explicit SceneGeometry(Primitive primitive, QQuick3DObject *parent = nullptr);

    int vertexCount() const { return m_vertexCount; }

public slots:
    void updateVertices(const QByteArray &vertices, const QVector3D &minimum, const QVector3D &maximum);

signals:
    void vertexCountChanged();

private:
    int m_vertexCount = 0;
};
