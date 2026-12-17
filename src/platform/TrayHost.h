#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QRect>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

namespace macglass {

struct TrayIconInfo {
    QString id;
    quint64 seq = 0;
    quint32 hwnd = 0;
    quint32 uid = 0;
    quint32 pid = 0;
    quint32 callbackMsg = 0;
    int version = 0;
    bool hidden = false;
    QString tip;
    QString processName;
    QString exePath;
    quint64 iconRev = 0;
    QRect screenRectPx;
};

// 1:1 复刻原版 win32-bridge-tray.cs 的原生 C++ 系统托盘宿主：
// 1. 注册全透明置顶 Shell_TrayWnd 接收应用 Shell_NotifyIcon 的 WM_COPYDATA，并原样转发给 Explorer 真任务栏
// 2. 启动时向顶层窗口及 HWND_MESSAGE 窗口广播 TaskbarCreated，让微信 4.x / QQ / 飞书 / Clash 等全部重新上报图标与回调
// 3. 向菜单栏右侧暴露 icons 列表，并支持 clickIcon() / wakeByProcess() 直接投递托盘鼠标消息唤起藏进托盘的应用
class TrayHost : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList icons READ icons NOTIFY iconsChanged)
    Q_PROPERTY(QVariantList allIcons READ allIcons NOTIFY iconsChanged)

public:
    explicit TrayHost(QObject* parent = nullptr);
    ~TrayHost() override;

    void start();
    void stop();
    // 控制是否置顶拦截 Shell_TrayWnd：显示 Windows 原生任务栏时必须退让，避免与 Win11 托盘溢出窗口死锁
    void setInterceptEnabled(bool enabled);

    QVariantList icons() const { return m_qmlIcons; }
    QVariantList allIcons() const { return m_allQmlIcons; }
    void setHiddenTrayKeys(const QStringList& keys);

    // 供菜单栏托盘条点击：button = "left" | "right" | "double"，x/y 为物理像素坐标
    Q_INVOKABLE void clickIcon(const QString& id, const QString& button, int physX, int physY, bool wake = false);
    // 供灵动岛 / Dock 唤醒藏进托盘的应用（如微信 4.x / QQ / 飞书 / 钉钉 / Clash）
    Q_INVOKABLE bool wakeByProcess(const QString& processName);
    // 供 Dock 判断某固定应用是否正在系统托盘运行（显示底部运行小圆点）
    bool hasProcess(const QString& processName) const;
    // 供菜单栏同步托盘图标在屏幕上的物理坐标（用于响应 Shell_NotifyIconGetRect）
    Q_INVOKABLE void updateIconRect(const QString& id, int leftPx, int topPx, int rightPx, int bottomPx);

    // 供 TrayIconProvider 线程安全读取 HICON 转换后的 QImage
    QImage imageForId(const QString& id) const;

signals:
    void iconsChanged();

private slots:
    void flushIcons();
    void onTopmostTick();
    void onHousekeepTick();
    void onRebroadcastTick();

private:
    void makeTopmost();
    void demoteFromTopmost();
    void broadcastTaskbarCreated();
    void scheduleFlush();
    bool handleTrayData(const void* data, int cb);
    bool handleIconRect(const void* data, int cb, qintptr& outResult);
    void sendTrayMouse(const TrayIconInfo& ic, unsigned int mouseMsg, int x, int y, bool usePost);

#ifdef _WIN32
    static qintptr __stdcall wndProc(void* hwnd, unsigned int msg, quintptr wp, qintptr lp);
#endif

    void* m_hwnd = nullptr;
    void* m_lastExplorerTray = nullptr;
    unsigned int m_msgTaskbarCreated = 0;
    qint64 m_lastBroadcastMs = 0;
    quint64 m_seqCounter = 0;
    bool m_running = false;
    bool m_interceptEnabled = true;
    bool m_flushPending = false;
    int m_startupBroadcastStep = 0;

    QHash<QString, TrayIconInfo> m_icons;
    QSet<QString> m_modifyNudged;
    mutable QMutex m_imgMutex;
    QHash<QString, QImage> m_iconImages;
    QSet<QString> m_hiddenTrayKeys;
    QVariantList m_qmlIcons;
    QVariantList m_allQmlIcons;

    QTimer m_flushTimer;
    QTimer m_topmostTimer;
    QTimer m_housekeepTimer;
    QTimer m_rebroadcastTimer;
};

class TrayIconProvider : public QQuickImageProvider {
public:
    explicit TrayIconProvider(TrayHost* host);
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    TrayHost* m_host = nullptr;
};

} // namespace macglass
