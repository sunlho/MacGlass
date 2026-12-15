#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

namespace macglass {

struct SystemNotification {
    qint64 orderId = 0;
    quint64 hwnd = 0;
    QString aumid;
    QString appName;
    QString title;
    QString body;
    QString accentColor;
    QString iconUrl;
    QString processName;
    QString exePath;
    qint64 timestampMs = 0;
};

// 原生 Windows 系统通知监听器：
// 直接以只读 SQLite 监听 %LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db，
// 零 PowerShell、零外部依赖实时捕获微信 / QQ / 飞书 / 系统 Toast 通知。
class NotificationListener : public QObject {
    Q_OBJECT

public:
    explicit NotificationListener(QObject* parent = nullptr);
    ~NotificationListener() override;

    void start();
    void stop();

signals:
    void notificationArrived(const macglass::SystemNotification& notif);

private slots:
    void schedulePoll();
    void pollDatabase();
    void handleShellFlash(quint64 hwnd);

private:
    void startShellHook();
    void stopShellHook();

    QString m_dbDir;
    QString m_dbPath;
    QString m_connectionName;
    QFileSystemWatcher m_watcher;
    QTimer m_debounceTimer;
    QTimer m_fallbackTimer;
    qint64 m_lastSeenOrder = -1;
    bool m_initialized = false;
    bool m_running = false;
    void* m_shellHookHwnd = nullptr;
    unsigned int m_shellHookMsg = 0;
    QHash<QString, qint64> m_flashCooldown;
};

} // namespace macglass
