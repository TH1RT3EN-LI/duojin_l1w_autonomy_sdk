#include "maplibrary.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace {
constexpr qint64 maxRecordsBytes = 16 * 1024 * 1024;

QString defaultRecordsFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/map-records.json");
}
}

MapLibrary::MapLibrary(QObject *parent) : MapLibrary(defaultRecordsFile(), parent) {}

MapLibrary::MapLibrary(const QString &filePath, QObject *parent)
    : QObject(parent), m_file(filePath) {
    if (!QFileInfo::exists(m_file))
        return;

    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly)) {
        m_storageReadable = false;
        m_error = tr("无法读取本机地图记录：%1").arg(file.errorString());
        return;
    }
    if (file.size() > maxRecordsBytes) {
        m_storageReadable = false;
        m_error = tr("本机地图记录过大，已保留原文件");
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (file.error() != QFileDevice::NoError || parseError.error != QJsonParseError::NoError
        || !document.isArray()) {
        m_storageReadable = false;
        m_error = tr("本机地图记录无法解析，已保留原文件");
        return;
    }
    m_records = document.array().toVariantList();
    if (!m_records.isEmpty()) select(m_records.first().toMap().value("id").toString());
}

QVariantList MapLibrary::entries() const {
    QVariantList result;
    for (const QVariant &value : m_records) {
        QVariantMap metadata = value.toMap();
        metadata.remove(QStringLiteral("points"));
        result.append(metadata);
    }
    return result;
}

bool MapLibrary::commit(const QVariantList &records) {
    if (!m_storageReadable)
        return false;
    QSaveFile file(m_file);
    const QByteArray data = QJsonDocument(QJsonArray::fromVariantList(records)).toJson(QJsonDocument::Compact);
    if (data.size() > maxRecordsBytes) {
        m_error = tr("本机地图记录过大，无法保存");
        emit errorChanged();
        return false;
    }
    if (!QDir().mkpath(QFileInfo(m_file).absolutePath())) {
        m_error = tr("无法创建本机地图记录目录");
        emit errorChanged();
        return false;
    }
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        m_error = tr("无法保存本机地图记录：%1").arg(file.errorString());
        emit errorChanged();
        return false;
    }
    m_records = records;
    m_error.clear();
    emit errorChanged();
    emit changed();
    return true;
}

bool MapLibrary::record(const QVariantMap &record) {
    if (record.value("path").toString().isEmpty() || record.value("host").toString().isEmpty())
        return false;
    QVariantMap saved = record;
    QVariantList points = saved.value("points").toList();
    const int stride = qBound(2, saved.value("stride").toInt(), 3);
    if (points.size() > 12000) points = points.mid(0, 12000 - 12000 % stride);
    saved["points"] = points;
    saved["stride"] = stride;
    QVariantList records = m_records;
    for (qsizetype i = records.size(); i > 0; --i) {
        const QVariantMap old = records.at(i - 1).toMap();
        if (old.value("path") == saved.value("path") && old.value("host") == saved.value("host")) {
            saved["id"] = old.value("id");
            saved["name"] = old.value("name");
            records.removeAt(i - 1);
        }
    }
    if (saved.value("id").toString().isEmpty())
        saved["id"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
    records.prepend(saved);
    // Previews are bounded. Removing a local record never deletes the robot-side map.
    while (records.size() > 64) records.removeLast();
    if (!commit(records)) return false;
    select(saved.value("id").toString());
    return true;
}

void MapLibrary::select(const QString &id) {
    m_selected.clear();
    for (const QVariant &value : m_records) {
        if (value.toMap().value("id").toString() == id) { m_selected = value.toMap(); break; }
    }
    emit selectionChanged();
}

bool MapLibrary::rename(const QString &id, const QString &name) {
    const QString clean = name.trimmed();
    if (clean.isEmpty() || clean.size() > 80) {
        m_error = tr("地图名称应为 1–80 个字符");
        emit errorChanged();
        return false;
    }
    QVariantList records = m_records;
    for (qsizetype i = 0; i < records.size(); ++i) {
        QVariantMap value = records.at(i).toMap();
        if (value.value("id").toString() != id) continue;
        value["name"] = clean;
        records[i] = value;
        if (!commit(records)) return false;
        select(id);
        return true;
    }
    return false;
}

bool MapLibrary::remove(const QString &id) {
    QVariantList records = m_records;
    for (qsizetype i = 0; i < records.size(); ++i) {
        if (records.at(i).toMap().value("id").toString() != id) continue;
        records.removeAt(i);
        if (!commit(records)) return false;
        select(records.isEmpty() ? QString() : records.first().toMap().value("id").toString());
        return true;
    }
    return false;
}
