#include "scenegeometry.h"

SceneGeometry::SceneGeometry(Primitive primitive, QQuick3DObject *parent)
    : QQuick3DGeometry(parent)
{
    setStride(3 * sizeof(float));
    setPrimitiveType(primitive == Primitive::Points
                         ? QQuick3DGeometry::PrimitiveType::Points
                         : QQuick3DGeometry::PrimitiveType::LineStrip);
    addAttribute(QQuick3DGeometry::Attribute::PositionSemantic,
                 0,
                 QQuick3DGeometry::Attribute::F32Type);
    setBounds(QVector3D(-1.0f, -1.0f, -1.0f), QVector3D(1.0f, 1.0f, 1.0f));
}

void SceneGeometry::updateVertices(const QByteArray &vertices,
                                   const QVector3D &minimum,
                                   const QVector3D &maximum)
{
    setVertexData(vertices);
    if (!vertices.isEmpty())
        setBounds(minimum, maximum);

    const int count = vertices.size() / static_cast<int>(3 * sizeof(float));
    if (m_vertexCount != count) {
        m_vertexCount = count;
        emit vertexCountChanged();
    }

    update();
}
