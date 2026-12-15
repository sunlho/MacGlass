#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "core/SettingsStore.h"
#include "platform/ForegroundMonitor.h"
#include "platform/TaskbarManager.h"
#include "platform/TrayHost.h"
#include "platform/WindowManager.h"

namespace macglass {

class DockController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList pinnedItems READ pinnedItems NOTIFY dockItemsChanged)
    Q_PROPERTY(QVariantList runningItems READ runningItems NOTIFY dockItemsChanged)
    Q_PROPERTY(QVariantList minimizedItems READ minimizedItems NOTIFY dockItemsChanged)
    Q_PROPERTY(qint64 recycleCount READ recycleCount NOTIFY recycleCountChanged)
    Q_PROPERTY(bool foregroundFullscreen READ foregroundFullscreen NOTIFY foregroundFullscreenChanged)
    Q_PROPERTY(bool gameFullscreen READ gameFullscreen NOTIFY foregroundFullscreenChanged)

public:
    DockController(SettingsStore* settings, WindowManager* windowManager,
                   TaskbarManager* taskbarManager, TrayHost* trayHost = nullptr,
                   ForegroundMonitor* foregroundMonitor = nullptr,
                   QObject* parent = nullptr);

    QVariantList pinnedItems() const { return m_pinnedItems; }
    QVariantList runningItems() const { return m_runningItems; }
    QVariantList minimizedItems() const { return m_minimizedItems; }
    qint64 recycleCount() const { return m_recycleCount; }
    bool foregroundFullscreen() const { return m_foregroundFullscreen; }
    bool gameFullscreen() const { return m_gameFullscreen; }

    Q_INVOKABLE void refreshNow();
    Q_INVOKABLE void activatePinned(const QString& id, const QString& target, quint64 hwnd);
    Q_INVOKABLE void activateWindow(quint64 hwnd);
    Q_INVOKABLE void launchNewWindow(const QString& target);
    Q_INVOKABLE void minimizeWindow(quint64 hwnd);
    Q_INVOKABLE void closeWindow(quint64 hwnd);
    Q_INVOKABLE void pinRunningApp(const QString& name, const QString& processName, const QString& exePath);
    Q_INVOKABLE QString pinDroppedPath(const QString& localPath);
    Q_INVOKABLE bool isPinnableDrop(const QStringList& rawUrls) const;
    Q_INVOKABLE bool openFilesWithApp(const QString& target, const QString& exePath,
                                      const QString& processName, const QStringList& rawUrls);
    Q_INVOKABLE void unpinApp(const QString& id);
    Q_INVOKABLE void reorderPinnedApp(int fromIndex, int toIndex);
    Q_INVOKABLE void resetDefaultPinnedApps();
    Q_INVOKABLE void openDownloads();
    Q_INVOKABLE QVariantList listDownloadsStack(int maxItems = 24) const;
    Q_INVOKABLE void openPath(const QString& path);
    Q_INVOKABLE void revealInExplorer(const QString& path);
    Q_INVOKABLE QVariantList windowsForProcess(const QString& processName) const;
    Q_INVOKABLE void openRecycleBin();
    Q_INVOKABLE void emptyRecycleBin();
    Q_INVOKABLE void toggleTheme();
    Q_INVOKABLE void toggleGlassStyle();
    Q_INVOKABLE void toggleHideTaskbar();
    Q_INVOKABLE void toggleAutoHide();

signals:
    void dockItemsChanged();
    void recycleCountChanged();
    void foregroundFullscreenChanged();
    void virtualTargetTriggered(const QString& target);

private:
    static QString makeExeIconUrl(const QString& exePath);
    static QString makeBuiltinIconUrl(const QString& iconKey);
    static QString displayNameForWindow(const NativeWindowInfo& win);

    SettingsStore* m_settings = nullptr;
    WindowManager* m_windowManager = nullptr;
    TaskbarManager* m_taskbarManager = nullptr;
    TrayHost* m_trayHost = nullptr;
    ForegroundMonitor* m_foregroundMonitor = nullptr;
    QTimer m_pollTimer;

    QVariantList m_pinnedItems;
    QVariantList m_runningItems;
    QVariantList m_minimizedItems;
    QHash<QString, QVariantList> m_windowsByProcess;
    QHash<QString, qint64> m_runningOrder;
    qint64 m_runningSeq = 0;
    QHash<quint64, qint64> m_minOrder;
    qint64 m_minSeq = 0;
    qint64 m_recycleCount = 0;
    bool m_foregroundFullscreen = false;
    bool m_gameFullscreen = false;
    QString m_lastFingerprint;
    int m_thumbTickCounter = 0;
};

} // namespace macglass
