#pragma once

#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QString>
#include <QTcpServer>
#include <QTimer>
#include <QVariantList>

#include "platform/NotificationListener.h"
#include "platform/TrayHost.h"
#include "platform/WindowManager.h"

namespace macglass {

class IslandController : public QObject {
    Q_OBJECT

    // ---- 正在播放（SMTC） ----
    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaPlaying READ mediaPlaying NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaArtist READ mediaArtist NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaArtUrl READ mediaArtUrl NOTIFY mediaChanged)
    Q_PROPERTY(double mediaPosition READ mediaPosition NOTIFY mediaChanged)
    Q_PROPERTY(double mediaDuration READ mediaDuration NOTIFY mediaChanged)

    // ---- 番茄钟计时 ----
    Q_PROPERTY(bool pomoRunning READ pomoRunning NOTIFY pomoChanged)
    Q_PROPERTY(bool pomoActive READ pomoActive NOTIFY pomoChanged)
    Q_PROPERTY(QString pomoMode READ pomoMode NOTIFY pomoChanged)
    Q_PROPERTY(QString pomoText READ pomoText NOTIFY pomoChanged)
    Q_PROPERTY(double pomoProgress READ pomoProgress NOTIFY pomoChanged)

    // ---- 音量 HUD ----
    Q_PROPERTY(bool hudVisible READ hudVisible NOTIFY hudChanged)
    Q_PROPERTY(QString hudLabel READ hudLabel NOTIFY hudChanged)
    Q_PROPERTY(int hudValue READ hudValue NOTIFY hudChanged)
    Q_PROPERTY(bool hudMuted READ hudMuted NOTIFY hudChanged)

    // ---- 临时提示弹条（含本地 HTTP 43821 通知 + Windows 系统通知） ----
    Q_PROPERTY(bool alertVisible READ alertVisible NOTIFY alertChanged)
    Q_PROPERTY(QString alertTitle READ alertTitle NOTIFY alertChanged)
    Q_PROPERTY(QString alertBody READ alertBody NOTIFY alertChanged)
    Q_PROPERTY(QString alertAccent READ alertAccent NOTIFY alertChanged)
    Q_PROPERTY(QString alertIconUrl READ alertIconUrl NOTIFY alertChanged)
    Q_PROPERTY(QString alertAppName READ alertAppName NOTIFY alertChanged)

    // ---- 常驻未读消息胶囊（alert 结束后缩回紧凑态继续提醒，切回应用或点击自动清除） ----
    Q_PROPERTY(bool hasUnreadMsg READ hasUnreadMsg NOTIFY unreadChanged)
    Q_PROPERTY(QVariantList unreadApps READ unreadApps NOTIFY unreadChanged)
    Q_PROPERTY(QString latestUnreadLabel READ latestUnreadLabel NOTIFY unreadChanged)
    Q_PROPERTY(int unreadAppCount READ unreadAppCount NOTIFY unreadChanged)

    // ---- 文件暂存架 ----
    Q_PROPERTY(QVariantList shelfItems READ shelfItems NOTIFY shelfChanged)

public:
    IslandController(QString smtcScriptPath, WindowManager* windowManager,
                     TrayHost* trayHost = nullptr, QObject* parent = nullptr);
    ~IslandController() override;

    bool hasMedia() const { return m_hasMedia; }
    bool mediaPlaying() const { return m_mediaPlaying; }
    QString mediaTitle() const { return m_mediaTitle; }
    QString mediaArtist() const { return m_mediaArtist; }
    QString mediaArtUrl() const { return m_mediaArtUrl; }
    double mediaPosition() const { return m_mediaPosition; }
    double mediaDuration() const { return m_mediaDuration; }

    bool pomoRunning() const { return m_pomoRunning; }
    bool pomoActive() const { return m_pomoRunning || m_pomoSeconds < m_pomoTotalSeconds; }
    QString pomoMode() const { return m_pomoMode; }
    QString pomoText() const;
    double pomoProgress() const;

    bool hudVisible() const { return m_hudVisible; }
    QString hudLabel() const { return m_hudLabel; }
    int hudValue() const { return m_hudValue; }
    bool hudMuted() const { return m_hudMuted; }

    bool alertVisible() const { return m_alertVisible; }
    QString alertTitle() const { return m_alertTitle; }
    QString alertBody() const { return m_alertBody; }
    QString alertAccent() const { return m_alertAccent; }
    QString alertIconUrl() const { return m_alertIconUrl; }
    QString alertAppName() const { return m_alertAppName; }

    bool hasUnreadMsg() const { return !m_unreadApps.isEmpty(); }
    QVariantList unreadApps() const { return m_unreadApps; }
    QString latestUnreadLabel() const;
    int unreadAppCount() const { return m_unreadApps.size(); }

    QVariantList shelfItems() const { return m_shelfItems; }

    // 媒体控制
    Q_INVOKABLE void mediaPrev() const;
    Q_INVOKABLE void mediaPlayPause() const;
    Q_INVOKABLE void mediaNext() const;

    // 番茄钟控制
    Q_INVOKABLE void togglePomo();
    Q_INVOKABLE void resetPomo();
    Q_INVOKABLE void setPomoPreset(int minutes, const QString& mode);

    // 临时提示 & 系统通知
    Q_INVOKABLE void pushAlert(const QString& title, const QString& body,
                               const QString& accent = QStringLiteral("#0A84FF"));
    Q_INVOKABLE void dismissAlert();
    Q_INVOKABLE void activateCurrentAlert();
    Q_INVOKABLE void openLatestUnread();
    Q_INVOKABLE void clearUnread();

public slots:
    void pushSystemNotification(const macglass::SystemNotification& notif);

    // 文件暂存架
    Q_INVOKABLE void addShelfPath(const QString& rawPath);
    Q_INVOKABLE void removeShelfIndex(int index);
    Q_INVOKABLE void clearShelf();
    Q_INVOKABLE void openShelfItem(const QString& path) const;
    Q_INVOKABLE void revealShelfItem(const QString& path) const;

signals:
    void mediaChanged();
    void pomoChanged();
    void hudChanged();
    void alertChanged();
    void unreadChanged();
    void shelfChanged();

private slots:
    void pollSmtc();
    void onSmtcStdout();
    void onPomoTick();
    void pollSystemVolume();
    void pollForegroundUnread();
    void onNotifyHttpConnection();

private:
    struct AlertItem {
        QString title;
        QString body;
        QString accent;
        QString iconUrl;
        QString appName;
        QString processName;
        QString exePath;
        quint64 hwnd = 0;
    };

    void startSmtcLoop();
    void startNotifyServer();
    void showNextAlert();
    void activateAppByInfo(quint64 hwnd, const QString& proc, const QString& exe, const QString& appName = {});
    void removeUnreadByProcess(const QString& proc);
    bool readMasterVolume(int& outPercent, bool& outMuted) const;

    QString m_smtcScriptPath;
    WindowManager* m_windowManager = nullptr;
    TrayHost* m_trayHost = nullptr;

    // SMTC
    QProcess m_smtcProc;
    QByteArray m_smtcBuf;
    QTimer m_smtcTimer;
    bool m_hasMedia = false;
    bool m_mediaPlaying = false;
    QString m_mediaTitle;
    QString m_mediaArtist;
    QString m_mediaArtUrl;
    double m_mediaPosition = 0.0;
    double m_mediaDuration = 0.0;

    // 番茄钟
    QTimer m_pomoTimer;
    bool m_pomoRunning = false;
    QString m_pomoMode = QStringLiteral("focus");
    int m_pomoTotalSeconds = 25 * 60;
    int m_pomoSeconds = 25 * 60;

    // 音量 HUD
    QTimer m_volTimer;
    QTimer m_hudHideTimer;
    bool m_volInitialized = false;
    int m_lastVolPercent = -1;
    bool m_lastVolMuted = false;
    bool m_hudVisible = false;
    QString m_hudLabel = QStringLiteral("音量");
    int m_hudValue = 0;
    bool m_hudMuted = false;

    // 临时提示 + 本地 HTTP 服务
    QTcpServer m_notifyServer;
    QQueue<AlertItem> m_alertQueue;
    QTimer m_alertTimer;
    bool m_alertVisible = false;
    QString m_alertTitle;
    QString m_alertBody;
    QString m_alertAccent = QStringLiteral("#0A84FF");
    QString m_alertIconUrl;
    QString m_alertAppName;
    QString m_alertProcessName;
    QString m_alertExePath;
    quint64 m_alertHwnd = 0;

    // 常驻未读消息胶囊
    QVariantList m_unreadApps;
    QTimer m_unreadFgTimer;

    // 文件暂存架
    QVariantList m_shelfItems;
};

} // namespace macglass
