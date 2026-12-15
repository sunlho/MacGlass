#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include "platform/ForegroundMonitor.h"
#include "platform/WindowManager.h"

namespace macglass {

class MenuBarController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString foregroundAppName READ foregroundAppName NOTIFY stateChanged)
    Q_PROPERTY(quint64 foregroundHwnd READ foregroundHwnd NOTIFY stateChanged)
    Q_PROPERTY(int memoryPercent READ memoryPercent NOTIFY stateChanged)
    Q_PROPERTY(QString memorySummary READ memorySummary NOTIFY stateChanged)
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY stateChanged)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY stateChanged)
    Q_PROPERTY(bool batteryCharging READ batteryCharging NOTIFY stateChanged)
    Q_PROPERTY(QString clockText READ clockText NOTIFY clockChanged)
    Q_PROPERTY(bool trueFullscreen READ trueFullscreen NOTIFY stateChanged)
    Q_PROPERTY(bool gameFullscreen READ gameFullscreen NOTIFY stateChanged)
    Q_PROPERTY(bool foregroundMaximized READ foregroundMaximized NOTIFY stateChanged)
    Q_PROPERTY(QString osVersionText READ osVersionText CONSTANT)
    Q_PROPERTY(QString cpuNameText READ cpuNameText CONSTANT)
    Q_PROPERTY(QString totalMemoryText READ totalMemoryText CONSTANT)

public:
    explicit MenuBarController(WindowManager* windowManager,
                               ForegroundMonitor* foregroundMonitor = nullptr,
                               QObject* parent = nullptr);

    QString foregroundAppName() const { return m_foregroundAppName; }
    quint64 foregroundHwnd() const { return m_foregroundHwnd; }
    int memoryPercent() const { return m_memoryPercent; }
    QString memorySummary() const { return m_memorySummary; }
    bool hasBattery() const { return m_hasBattery; }
    int batteryPercent() const { return m_batteryPercent; }
    bool batteryCharging() const { return m_batteryCharging; }
    QString clockText() const { return m_clockText; }
    bool trueFullscreen() const { return m_trueFullscreen; }
    bool gameFullscreen() const { return m_gameFullscreen; }
    bool foregroundMaximized() const { return m_foregroundMaximized; }
    QString osVersionText() const { return m_osVersionText; }
    QString cpuNameText() const { return m_cpuNameText; }
    QString totalMemoryText() const { return m_totalMemoryText; }

    Q_INVOKABLE void lockScreen() const;
    Q_INVOKABLE void sleepSystem() const;
    Q_INVOKABLE void restartSystem() const;
    Q_INVOKABLE void shutdownSystem() const;
    Q_INVOKABLE void openSystemSettings() const;
    Q_INVOKABLE void openTaskManager() const;
    Q_INVOKABLE void minimizeForeground() const;
    Q_INVOKABLE void toggleMaximizeForeground() const;
    Q_INVOKABLE void closeForeground() const;
    Q_INVOKABLE void minimizeAllWindows() const;
    Q_INVOKABLE void sendEditShortcut(const QString& action) const;

signals:
    void stateChanged();
    void clockChanged();
    void requestAppQuit();

private:
    void syncForegroundState();
    void refreshSystemState();
    void refreshClock();
    void loadHardwareInfo();

    WindowManager* m_windowManager = nullptr;
    ForegroundMonitor* m_foregroundMonitor = nullptr;
    QTimer m_pollTimer;
    QTimer m_clockTimer;

    QString m_foregroundAppName = QStringLiteral("桌面");
    quint64 m_foregroundHwnd = 0;
    int m_memoryPercent = 0;
    QString m_memorySummary;
    bool m_hasBattery = false;
    int m_batteryPercent = 100;
    bool m_batteryCharging = false;
    QString m_clockText;
    bool m_trueFullscreen = false;
    bool m_gameFullscreen = false;
    bool m_foregroundMaximized = false;

    QString m_osVersionText;
    QString m_cpuNameText;
    QString m_totalMemoryText;
};

} // namespace macglass
