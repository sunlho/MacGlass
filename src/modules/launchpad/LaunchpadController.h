#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <QWindow>

#include "core/SettingsStore.h"
#include "modules/launchpad/LaunchpadStore.h"
#include "platform/WindowManager.h"

namespace macglass {

class LaunchpadController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY isOpenChanged)
    Q_PROPERTY(bool pickingFiles READ pickingFiles NOTIFY pickingFilesChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(bool canEdit READ canEdit NOTIFY gridEntriesChanged)
    Q_PROPERTY(int totalAppCount READ totalAppCount NOTIFY gridEntriesChanged)
    Q_PROPERTY(QVariantList gridEntries READ gridEntries NOTIFY gridEntriesChanged)

public:
    LaunchpadController(LaunchpadStore* store, SettingsStore* settings, WindowManager* windowManager,
                        QObject* parent = nullptr);

    bool isOpen() const { return m_isOpen; }
    bool pickingFiles() const { return m_pickingFiles; }
    QString searchQuery() const { return m_searchQuery; }
    bool canEdit() const { return m_searchQuery.trimmed().isEmpty(); }
    int totalAppCount() const;
    QVariantList gridEntries() const { return m_gridEntries; }

    void setSearchQuery(const QString& query);

    Q_INVOKABLE void open();
    Q_INVOKABLE void close();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void notifyClosed();

    Q_INVOKABLE void pickAndAddApps(QWindow* ownerWindow = nullptr);
    Q_INVOKABLE QString addDroppedUrls(const QStringList& rawUrls);
    Q_INVOKABLE QString addAppsFromPaths(const QStringList& localPaths);
    Q_INVOKABLE void removeApp(const QString& id);

    Q_INVOKABLE void launchApp(const QString& path);
    Q_INVOKABLE void revealInExplorer(const QString& path);
    Q_INVOKABLE QString togglePinToDock(const QString& name, const QString& path, const QString& target);

    // 编辑模式布局操作（原子事务写入 SQLite launchpad.db）
    Q_INVOKABLE void moveGridItem(int fromIndex, int toIndex);
    Q_INVOKABLE void mergeGridItems(int dragIndex, int targetIndex);
    Q_INVOKABLE void moveFolderItem(const QString& folderId, int fromIndex, int toIndex);
    Q_INVOKABLE bool dragOutOfFolder(const QString& folderId, int appIndex, int insertAtGridIndex = -1);
    Q_INVOKABLE void renameFolder(const QString& folderId, const QString& newName);

signals:
    void isOpenChanged();
    void pickingFilesChanged();
    void openRequested();
    void closeRequested();
    void searchQueryChanged();
    void gridEntriesChanged();
    void toastMessage(const QString& msg);

private:
    struct ResolvedEntry {
        bool isFolder = false;
        LaunchpadRecord rec;
        QVector<LaunchpadRecord> folderApps;
    };

    static bool isSupportedAppPath(const QString& path);
    static bool isPathRevealable(const QString& path);
    static QString resolveShortcutTarget(const QString& lnkPath);

    void loadFromStore();
    void persistEntries(const QVector<ResolvedEntry>& entries);
    QVector<ResolvedEntry> buildTopLevelEntries() const;
    void rebuildGrid();
    QVariantMap appRecordToMap(const LaunchpadRecord& rec) const;
    QVariantMap entryToMap(const ResolvedEntry& entry) const;
    QString pinnedIdFor(const QString& name, const QString& path, const QString& target) const;
    bool hasPathAlready(const QString& path) const;

    LaunchpadStore* m_store = nullptr;
    SettingsStore* m_settings = nullptr;
    WindowManager* m_windowManager = nullptr;

    bool m_isOpen = false;
    bool m_pickingFiles = false;
    QString m_searchQuery;

    QVector<LaunchpadRecord> m_records;
    QVariantList m_gridEntries;
};

} // namespace macglass
