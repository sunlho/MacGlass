#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace macglass {

class ForegroundMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(quint64 foregroundHwnd READ foregroundHwnd NOTIFY stateChanged)
    Q_PROPERTY(QString foregroundProcess READ foregroundProcess NOTIFY stateChanged)
    Q_PROPERTY(QString foregroundAppName READ foregroundAppName NOTIFY stateChanged)
    Q_PROPERTY(bool foregroundMaximized READ foregroundMaximized NOTIFY stateChanged)
    Q_PROPERTY(bool trueFullscreen READ trueFullscreen NOTIFY stateChanged)
    Q_PROPERTY(bool gameFullscreen READ gameFullscreen NOTIFY stateChanged)
    Q_PROPERTY(bool fullscreenOrMaximized READ fullscreenOrMaximized NOTIFY stateChanged)

public:
    explicit ForegroundMonitor(QObject* parent = nullptr);
    ~ForegroundMonitor() override;

    void start();
    void stop();
    Q_INVOKABLE void refreshNow();

    quint64 foregroundHwnd() const { return m_foregroundHwnd; }
    QString foregroundProcess() const { return m_foregroundProcess; }
    QString foregroundAppName() const { return m_foregroundAppName; }
    bool foregroundMaximized() const { return m_foregroundMaximized; }
    bool trueFullscreen() const { return m_trueFullscreen; }
    bool gameFullscreen() const { return m_gameFullscreen; }
    bool fullscreenOrMaximized() const { return m_trueFullscreen || m_foregroundMaximized; }

signals:
    void stateChanged();
    void foregroundChanged(quint64 hwnd, const QString& processName, const QString& appName);
    void fullscreenChanged(bool trueFullscreen, bool gameFullscreen, bool foregroundMaximized);

private:
    void scheduleRefresh();

#ifdef _WIN32
    static void CALLBACK winEventProc(
        HWINEVENTHOOK hook,
        DWORD event,
        HWND hwnd,
        LONG idObject,
        LONG idChild,
        DWORD eventThread,
        DWORD eventTime);

    static bool isWindowTrueFullscreen(HWND fg, bool& outGameFs);

    HWINEVENTHOOK m_fgHook = nullptr;
    HWINEVENTHOOK m_minHook = nullptr;
    HWINEVENTHOOK m_locHook = nullptr;
    HWINEVENTHOOK m_destroyHook = nullptr;
    static ForegroundMonitor* s_instance;
#endif

    QTimer m_debounceTimer;
    QTimer m_fallbackTimer;

    quint64 m_foregroundHwnd = 0;
    QString m_foregroundProcess;
    QString m_foregroundAppName = QStringLiteral("桌面");
    bool m_foregroundMaximized = false;
    bool m_trueFullscreen = false;
    bool m_gameFullscreen = false;
    bool m_started = false;
};

} // namespace macglass
