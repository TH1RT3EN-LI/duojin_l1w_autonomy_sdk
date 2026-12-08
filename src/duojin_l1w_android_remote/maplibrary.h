#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class MapLibrary : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY selectionChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
public:
    explicit MapLibrary(QObject *parent = nullptr);
    explicit MapLibrary(const QString &filePath, QObject *parent = nullptr);
    QVariantList entries() const;
    QVariantMap selected() const { return m_selected; }
    QString error() const { return m_error; }
    Q_INVOKABLE bool record(const QVariantMap &record);
    Q_INVOKABLE void select(const QString &id);
    Q_INVOKABLE bool rename(const QString &id, const QString &name);
    Q_INVOKABLE bool remove(const QString &id);
signals:
    void changed();
    void selectionChanged();
    void errorChanged();
private:
    bool commit(const QVariantList &records);
    QVariantList m_records;
    QVariantMap m_selected;
    QString m_error;
    QString m_file;
    bool m_storageReadable = true;
};
