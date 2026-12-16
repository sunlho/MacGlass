#include "modules/launchpad/LaunchpadStore.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariant>
#include <atomic>

namespace macglass {

namespace {

std::atomic_int g_lpDbSeq{0};

} // namespace

LaunchpadStore::LaunchpadStore(QString dbPath)
    : m_dbPath(std::move(dbPath))
    , m_connName(QStringLiteral("macglass_lp_%1").arg(g_lpDbSeq.fetch_add(1)))
{
}

LaunchpadStore::~LaunchpadStore()
{
    {
        QMutexLocker lock(&m_dbMutex);
        if (QSqlDatabase::contains(m_connName)) {
            {
                QSqlDatabase db = QSqlDatabase::database(m_connName, false);
                if (db.isOpen()) {
                    db.close();
                }
            }
            QSqlDatabase::removeDatabase(m_connName);
        }
    }
}

bool LaunchpadStore::open()
{
    QMutexLocker lock(&m_dbMutex);
    if (m_dbPath.isEmpty()) {
        return false;
    }
    QDir().mkpath(QFileInfo(m_dbPath).absolutePath());

    QSqlDatabase db = QSqlDatabase::contains(m_connName)
        ? QSqlDatabase::database(m_connName)
        : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connName);
    db.setDatabaseName(m_dbPath);
    if (!db.isOpen() && !db.open()) {
        return false;
    }

    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL;"));
    q.exec(QStringLiteral("PRAGMA synchronous=NORMAL;"));
    return q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS items ("
        "  id TEXT PRIMARY KEY,"
        "  is_folder INTEGER NOT NULL DEFAULT 0,"
        "  name TEXT NOT NULL,"
        "  path TEXT NOT NULL DEFAULT '',"
        "  target TEXT NOT NULL DEFAULT '',"
        "  parent_id TEXT NOT NULL DEFAULT '',"
        "  sort_order INTEGER NOT NULL DEFAULT 0,"
        "  icon_png BLOB"
        ");"));
}

QVector<LaunchpadRecord> LaunchpadStore::loadAll() const
{
    QVector<LaunchpadRecord> out;
    QMutexLocker lock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) {
        return out;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) {
        return out;
    }
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral(
            "SELECT id, is_folder, name, path, target, parent_id, sort_order, icon_png "
            "FROM items ORDER BY sort_order ASC, rowid ASC"))) {
        return out;
    }
    while (q.next()) {
        LaunchpadRecord r;
        r.id = q.value(0).toString();
        r.isFolder = q.value(1).toInt() != 0;
        r.name = q.value(2).toString();
        r.path = q.value(3).toString();
        r.target = q.value(4).toString();
        r.parentId = q.value(5).toString();
        r.sortOrder = q.value(6).toInt();
        r.iconPng = q.value(7).toByteArray();
        if (!r.iconPng.isEmpty()) {
            const_cast<LaunchpadStore*>(this)->cacheIconImage(r.id, r.iconPng);
        }
        out.push_back(std::move(r));
    }
    return out;
}

bool LaunchpadStore::upsertItem(const LaunchpadRecord& rec)
{
    QMutexLocker lock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO items "
        "(id, is_folder, name, path, target, parent_id, sort_order, icon_png) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(rec.id);
    q.addBindValue(rec.isFolder ? 1 : 0);
    q.addBindValue(rec.name);
    q.addBindValue(rec.path);
    q.addBindValue(rec.target);
    q.addBindValue(rec.parentId);
    q.addBindValue(rec.sortOrder);
    q.addBindValue(rec.iconPng);
    const bool ok = q.exec();
    if (ok && !rec.iconPng.isEmpty()) {
        cacheIconImage(rec.id, rec.iconPng);
    }
    return ok;
}

bool LaunchpadStore::removeItem(const QString& id)
{
    QMutexLocker lock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare(QStringLiteral("DELETE FROM items WHERE id = ?"));
    q.addBindValue(id);
    const bool ok = q.exec();
    if (ok) {
        evictIconImage(id);
    }
    return ok;
}

bool LaunchpadStore::renameItem(const QString& id, const QString& newName)
{
    QMutexLocker lock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE items SET name = ? WHERE id = ?"));
    q.addBindValue(newName);
    q.addBindValue(id);
    return q.exec();
}

bool LaunchpadStore::updateIconPng(const QString& id, const QByteArray& pngBytes)
{
    QMutexLocker lock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE items SET icon_png = ? WHERE id = ?"));
    q.addBindValue(pngBytes);
    q.addBindValue(id);
    const bool ok = q.exec();
    if (ok && !pngBytes.isEmpty()) {
        cacheIconImage(id, pngBytes);
    }
    return ok;
}

bool LaunchpadStore::replaceOrderAndParents(const QVector<LaunchpadRecord>& allRecords)
{
    QMutexLocker lock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) return false;
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) return false;

    if (!db.transaction()) {
        return false;
    }

    QSqlQuery del(db);
    if (!del.exec(QStringLiteral("DELETE FROM items"))) {
        db.rollback();
        return false;
    }

    QSqlQuery ins(db);
    ins.prepare(QStringLiteral(
        "INSERT INTO items (id, is_folder, name, path, target, parent_id, sort_order, icon_png) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
    for (const auto& rec : allRecords) {
        ins.addBindValue(rec.id);
        ins.addBindValue(rec.isFolder ? 1 : 0);
        ins.addBindValue(rec.name);
        ins.addBindValue(rec.path);
        ins.addBindValue(rec.target);
        ins.addBindValue(rec.parentId);
        ins.addBindValue(rec.sortOrder);
        ins.addBindValue(rec.iconPng);
        if (!ins.exec()) {
            db.rollback();
            return false;
        }
    }
    return db.commit();
}

void LaunchpadStore::cacheIconImage(const QString& id, const QByteArray& pngBytes)
{
    if (id.isEmpty() || pngBytes.isEmpty()) return;
    QImage img;
    if (img.loadFromData(pngBytes, "PNG")) {
        QMutexLocker lock(&m_iconMutex);
        m_iconCache.insert(id, img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
}

void LaunchpadStore::evictIconImage(const QString& id)
{
    QMutexLocker lock(&m_iconMutex);
    m_iconCache.remove(id);
}

QImage LaunchpadStore::iconImageForId(const QString& id) const
{
    const QString cleanId = id.section(QLatin1Char('?'), 0, 0);
    {
        QMutexLocker lock(&m_iconMutex);
        const auto it = m_iconCache.constFind(cleanId);
        if (it != m_iconCache.constEnd()) {
            return *it;
        }
    }
    // 未在内存缓存时从 SQLite 兜底读取
    QMutexLocker dbLock(&m_dbMutex);
    if (!QSqlDatabase::contains(m_connName)) return {};
    QSqlDatabase db = QSqlDatabase::database(m_connName);
    if (!db.isOpen()) return {};

    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT icon_png FROM items WHERE id = ?"));
    q.addBindValue(cleanId);
    if (q.exec() && q.next()) {
        const QByteArray blob = q.value(0).toByteArray();
        if (!blob.isEmpty()) {
            QImage img;
            if (img.loadFromData(blob, "PNG")) {
                img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                QMutexLocker iconLock(&m_iconMutex);
                m_iconCache.insert(cleanId, img);
                return img;
            }
        }
    }
    return {};
}

LaunchpadIconProvider::LaunchpadIconProvider(LaunchpadStore* store)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_store(store)
{
}

QImage LaunchpadIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    Q_UNUSED(requestedSize);
    QImage img = m_store ? m_store->iconImageForId(id) : QImage();
    if (size) {
        *size = img.size();
    }
    return img;
}

} // namespace macglass
