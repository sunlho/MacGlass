#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <cstdint>

namespace macglass {

struct NativeWindowInfo {
    quint64 hwnd = 0;
    quint32 pid = 0;
    QString title;
    QString processName;
    QString exePath;
    bool isMinimized = false;
    bool isForeground = false;
};

class WindowManager : public QObject {
    Q_OBJECT

public:
    explicit WindowManager(QObject* parent = nullptr);

    QVector<NativeWindowInfo> enumerateWindows() const;

    Q_INVOKABLE bool focusWindow(quint64 hwnd) const;
    // 1:1 原版 win32-bridge.cs WakeApp（Tier1 可见/最小化主窗 → Tier2 微信 Ctrl+Alt+W → Tier3 UIA 点击系统托盘图标）
    Q_INVOKABLE bool wakeAppByProcess(const QString& processName, const QString& appName = {}) const;
    Q_INVOKABLE bool minimizeWindow(quint64 hwnd) const;
    Q_INVOKABLE bool closeWindow(quint64 hwnd) const;
    Q_INVOKABLE bool launchTarget(const QString& target) const;
    Q_INVOKABLE bool launchWithArgs(const QString& target, const QString& arguments) const;
    Q_INVOKABLE bool openDownloadsFolder() const;
    Q_INVOKABLE bool openPath(const QString& path) const;
    Q_INVOKABLE bool revealInExplorer(const QString& path) const;
    Q_INVOKABLE bool openRecycleBin() const;
    Q_INVOKABLE bool emptyRecycleBin() const;
    Q_INVOKABLE qint64 recycleBinItemCount() const;
    Q_INVOKABLE bool isForegroundFullscreen() const;
    Q_INVOKABLE bool isForegroundTrueFullscreen() const;
};

} // namespace macglass
