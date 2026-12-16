#pragma once

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>
#include <QVector>

namespace macglass {

struct LaunchpadRecord {
    QString id;
    bool isFolder = false;
    QString name;
    QString path;      // 启动路径（.exe / .lnk / .url）
    QString target;    // 解析 .lnk 后的真实目标（若有）
    QString parentId;  // "" 表示顶层，否则为所属文件夹 id
    int sortOrder = 0;
    QByteArray iconPng;
};

class LaunchpadStore {
public:
    explicit LaunchpadStore(QString dbPath);
    ~LaunchpadStore();

    bool open();
    QVector<LaunchpadRecord> loadAll() const;

    bool upsertItem(const LaunchpadRecord& rec);
    bool removeItem(const QString& id);
    bool renameItem(const QString& id, const QString& newName);
    bool updateIconPng(const QString& id, const QByteArray& pngBytes);
    bool replaceOrderAndParents(const QVector<LaunchpadRecord>& allRecords);

    QImage iconImageForId(const QString& id) const;
    void cacheIconImage(const QString& id, const QByteArray& pngBytes);
    void evictIconImage(const QString& id);

private:
    QString m_dbPath;
    QString m_connName;
    mutable QMutex m_dbMutex;
    mutable QMutex m_iconMutex;
    mutable QHash<QString, QImage> m_iconCache;
};

class LaunchpadIconProvider : public QQuickImageProvider {
public:
    explicit LaunchpadIconProvider(LaunchpadStore* store);
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    LaunchpadStore* m_store = nullptr;
};

} // namespace macglass
