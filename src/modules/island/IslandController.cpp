#include "modules/island/IslandController.h"

#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <objbase.h>
#endif

namespace macglass {

IslandController::IslandController(QString smtcScriptPath, WindowManager* windowManager,
                                   TrayHost* trayHost, QObject* parent)
    : QObject(parent)
    , m_smtcScriptPath(std::move(smtcScriptPath))
    , m_windowManager(windowManager)
    , m_trayHost(trayHost)
{
    // 1. SMTC 常驻轮询（每 2 秒读一次，单进程常驻几乎 0 CPU）
    connect(&m_smtcProc, &QProcess::readyReadStandardOutput, this, &IslandController::onSmtcStdout);
    m_smtcTimer.setInterval(2000);
    connect(&m_smtcTimer, &QTimer::timeout, this, &IslandController::pollSmtc);
    startSmtcLoop();
    m_smtcTimer.start();

    // 2. 番茄钟每秒步进
    m_pomoTimer.setInterval(1000);
    connect(&m_pomoTimer, &QTimer::timeout, this, &IslandController::onPomoTick);

    // 3. 系统音量 HUD 监测（250ms 轻量轮询 COM Core Audio）
    m_volTimer.setInterval(250);
    connect(&m_volTimer, &QTimer::timeout, this, &IslandController::pollSystemVolume);
    m_volTimer.start();

    m_hudHideTimer.setSingleShot(true);
    m_hudHideTimer.setInterval(2000);
    connect(&m_hudHideTimer, &QTimer::timeout, this, [this]() {
        if (m_hudVisible) {
            m_hudVisible = false;
            emit hudChanged();
        }
    });

    // 4. 临时提示自动收起定时器
    m_alertTimer.setSingleShot(true);
    m_alertTimer.setInterval(4500);
    connect(&m_alertTimer, &QTimer::timeout, this, &IslandController::dismissAlert);

    // 4.5 未读消息自动清除监测（当用户切回对应应用前台时自动清除灵动岛未读胶囊）
    m_unreadFgTimer.setInterval(650);
    connect(&m_unreadFgTimer, &QTimer::timeout, this, &IslandController::pollForegroundUnread);
    m_unreadFgTimer.start();

    // 5. 本地 AI 通知 HTTP 接口：POST http://127.0.0.1:43821/notify/<source>
    startNotifyServer();
}

IslandController::~IslandController()
{
    if (m_smtcProc.state() != QProcess::NotRunning) {
        m_smtcProc.closeWriteChannel();
        if (!m_smtcProc.waitForFinished(600)) {
            m_smtcProc.kill();
            m_smtcProc.waitForFinished(400);
        }
    }
    m_notifyServer.close();
}

void IslandController::startSmtcLoop()
{
    if (m_smtcScriptPath.isEmpty() || !QFileInfo::exists(m_smtcScriptPath)) {
        return;
    }
    if (m_smtcProc.state() != QProcess::NotRunning) {
        return;
    }
    m_smtcBuf.clear();
    m_smtcProc.setProgram(QStringLiteral("powershell.exe"));
    m_smtcProc.setArguments({
        QStringLiteral("-NoProfile"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
        QStringLiteral("-File"), m_smtcScriptPath,
        QStringLiteral("-Loop")
    });
    m_smtcProc.start(QIODevice::ReadWrite);
}

void IslandController::pollSmtc()
{
    if (m_smtcScriptPath.isEmpty()) {
        return;
    }
    if (m_smtcProc.state() == QProcess::NotRunning) {
        startSmtcLoop();
        return;
    }
    if (m_smtcProc.state() == QProcess::Running) {
        m_smtcProc.write("\n");
    }
}

void IslandController::onSmtcStdout()
{
    m_smtcBuf.append(m_smtcProc.readAllStandardOutput());
    while (true) {
        const qsizetype nl = m_smtcBuf.indexOf('\n');
        if (nl < 0) {
            break;
        }
        const QByteArray line = m_smtcBuf.left(nl).trimmed();
        m_smtcBuf.remove(0, nl + 1);
        if (line.isEmpty() || !line.startsWith('{')) {
            continue;
        }
        try {
            const auto doc = nlohmann::json::parse(line.constData(), line.constData() + line.size());
            const bool nextHas = doc.value("hasSession", false);
            const bool nextPlaying = nextHas && doc.value("isPlaying", false);
            const QString nextTitle = nextHas ? QString::fromStdString(doc.value("title", "")) : QString();
            const QString nextArtist = nextHas ? QString::fromStdString(doc.value("artist", "")) : QString();
            const QString thumbPath = nextHas ? QString::fromStdString(doc.value("thumbnailPath", "")) : QString();
            const QString nextArtUrl = (!thumbPath.isEmpty() && QFileInfo::exists(thumbPath))
                ? QUrl::fromLocalFile(thumbPath).toString()
                : QString();
            const double nextPos = nextHas ? doc.value("position", 0.0) : 0.0;
            const double nextDur = nextHas ? doc.value("duration", 0.0) : 0.0;

            const bool changed = (nextHas != m_hasMedia) || (nextPlaying != m_mediaPlaying)
                || (nextTitle != m_mediaTitle) || (nextArtist != m_mediaArtist)
                || (nextArtUrl != m_mediaArtUrl)
                || (std::abs(nextPos - m_mediaPosition) >= 1.0)
                || (std::abs(nextDur - m_mediaDuration) >= 1.0);

            if (changed) {
                m_hasMedia = nextHas && !nextTitle.isEmpty();
                m_mediaPlaying = nextPlaying;
                m_mediaTitle = nextTitle;
                m_mediaArtist = nextArtist;
                m_mediaArtUrl = nextArtUrl;
                m_mediaPosition = nextPos;
                m_mediaDuration = nextDur;
                emit mediaChanged();
            }
        } catch (...) {
        }
    }
}

void IslandController::mediaPrev() const
{
#ifdef _WIN32
    keybd_event(VK_MEDIA_PREV_TRACK, 0, 0, 0);
    keybd_event(VK_MEDIA_PREV_TRACK, 0, KEYEVENTF_KEYUP, 0);
#endif
}

void IslandController::mediaPlayPause() const
{
#ifdef _WIN32
    keybd_event(VK_MEDIA_PLAY_PAUSE, 0, 0, 0);
    keybd_event(VK_MEDIA_PLAY_PAUSE, 0, KEYEVENTF_KEYUP, 0);
#endif
}

void IslandController::mediaNext() const
{
#ifdef _WIN32
    keybd_event(VK_MEDIA_NEXT_TRACK, 0, 0, 0);
    keybd_event(VK_MEDIA_NEXT_TRACK, 0, KEYEVENTF_KEYUP, 0);
#endif
}

QString IslandController::pomoText() const
{
    const int sec = std::max(0, m_pomoSeconds);
    const int m = sec / 60;
    const int s = sec % 60;
    return QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
}

double IslandController::pomoProgress() const
{
    if (m_pomoTotalSeconds <= 0) {
        return 0.0;
    }
    return std::clamp(1.0 - static_cast<double>(m_pomoSeconds) / static_cast<double>(m_pomoTotalSeconds), 0.0, 1.0);
}

void IslandController::togglePomo()
{
    if (m_pomoRunning) {
        m_pomoRunning = false;
        m_pomoTimer.stop();
    } else {
        if (m_pomoSeconds <= 0) {
            m_pomoSeconds = m_pomoTotalSeconds;
        }
        m_pomoRunning = true;
        m_pomoTimer.start();
    }
    emit pomoChanged();
}

void IslandController::resetPomo()
{
    m_pomoRunning = false;
    m_pomoTimer.stop();
    m_pomoSeconds = m_pomoTotalSeconds;
    emit pomoChanged();
}

void IslandController::setPomoPreset(int minutes, const QString& mode)
{
    m_pomoRunning = false;
    m_pomoTimer.stop();
    m_pomoMode = mode;
    m_pomoTotalSeconds = std::max(1, minutes) * 60;
    m_pomoSeconds = m_pomoTotalSeconds;
    emit pomoChanged();
}

void IslandController::onPomoTick()
{
    if (m_pomoSeconds > 0) {
        --m_pomoSeconds;
        emit pomoChanged();
    }
    if (m_pomoSeconds <= 0) {
        m_pomoRunning = false;
        m_pomoTimer.stop();
        emit pomoChanged();
        pushAlert(
            m_pomoMode == QLatin1String("focus") ? QStringLiteral("专注完成") : QStringLiteral("休息结束"),
            m_pomoMode == QLatin1String("focus") ? QStringLiteral("起来活动一下、喝口水吧") : QStringLiteral("准备开始下一轮专注"),
            QStringLiteral("#30D158"));
    }
}

bool IslandController::readMasterVolume(int& outPercent, bool& outMuted) const
{
#ifdef _WIN32
    static constexpr CLSID kClsidMMDeviceEnumerator = {
        0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}
    };
    static constexpr IID kIidMMDeviceEnumerator = {
        0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}
    };
    static constexpr IID kIidAudioEndpointVolume = {
        0x5CDF2C82, 0x841E, 0x4546, {0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A}
    };

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(comHr);
    bool ok = false;

    IMMDeviceEnumerator* enumerator = nullptr;
    if (SUCCEEDED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                   kIidMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator)))
        && enumerator) {
        IMMDevice* device = nullptr;
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) && device) {
            IAudioEndpointVolume* epVol = nullptr;
            if (SUCCEEDED(device->Activate(kIidAudioEndpointVolume, CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(&epVol)))
                && epVol) {
                float scalar = 0.0f;
                BOOL muted = FALSE;
                if (SUCCEEDED(epVol->GetMasterVolumeLevelScalar(&scalar))
                    && SUCCEEDED(epVol->GetMute(&muted))) {
                    outPercent = std::clamp(static_cast<int>(std::lround(scalar * 100.0f)), 0, 100);
                    outMuted = (muted != FALSE);
                    ok = true;
                }
                epVol->Release();
            }
            device->Release();
        }
        enumerator->Release();
    }

    if (needUninit) {
        CoUninitialize();
    }
    return ok;
#else
    Q_UNUSED(outPercent);
    Q_UNUSED(outMuted);
    return false;
#endif
}

void IslandController::pollSystemVolume()
{
    int pct = 0;
    bool muted = false;
    if (!readMasterVolume(pct, muted)) {
        return;
    }
    if (!m_volInitialized) {
        m_volInitialized = true;
        m_lastVolPercent = pct;
        m_lastVolMuted = muted;
        return;
    }
    if (pct != m_lastVolPercent || muted != m_lastVolMuted) {
        m_lastVolPercent = pct;
        m_lastVolMuted = muted;
        m_hudLabel = muted ? QStringLiteral("已静音") : QStringLiteral("音量");
        m_hudValue = muted ? 0 : pct;
        m_hudMuted = muted;
        m_hudVisible = true;
        m_hudHideTimer.start();
        emit hudChanged();
    }
}

void IslandController::startNotifyServer()
{
    connect(&m_notifyServer, &QTcpServer::newConnection,
            this, &IslandController::onNotifyHttpConnection);
    m_notifyServer.listen(QHostAddress::LocalHost, 43821);
}

void IslandController::onNotifyHttpConnection()
{
    while (QTcpSocket* sock = m_notifyServer.nextPendingConnection()) {
        auto* buf = new QByteArray();
        connect(sock, &QTcpSocket::readyRead, this, [this, sock, buf]() {
            buf->append(sock->readAll());
            const qsizetype headerEnd = buf->indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            const QByteArray headerPart = buf->left(headerEnd);
            const QByteArray bodyPart = buf->mid(headerEnd + 4);

            // 检查 Content-Length 确保完整读完 body
            int contentLen = 0;
            for (const QByteArray& hline : headerPart.split('\n')) {
                if (hline.toLower().startsWith("content-length:")) {
                    contentLen = hline.mid(15).trimmed().toInt();
                    break;
                }
            }
            if (bodyPart.size() < contentLen) {
                return;
            }

            // 解析路径 /notify/<source>
            const QByteArray firstLine = headerPart.split('\n').value(0).trimmed();
            const QList<QByteArray> parts = firstLine.split(' ');
            const QString reqPath = parts.size() >= 2 ? QString::fromUtf8(parts[1]) : QString();
            QString source = QStringLiteral("通知");
            if (reqPath.startsWith(QLatin1String("/notify/"))) {
                source = QUrl::fromPercentEncoding(reqPath.mid(8).section(QLatin1Char('?'), 0, 0).toUtf8());
                if (source.isEmpty()) {
                    source = QStringLiteral("AI 助手");
                }
            }

            QString title = source;
            QString body;
            const QByteArray bodyClean = bodyPart.left(contentLen > 0 ? contentLen : bodyPart.size()).trimmed();
            if (!bodyClean.isEmpty()) {
                try {
                    const auto doc = nlohmann::json::parse(bodyClean.constData(), bodyClean.constData() + bodyClean.size());
                    if (doc.is_object()) {
                        if (doc.contains("title") && doc["title"].is_string()) {
                            title = QString::fromStdString(doc["title"].get<std::string>());
                        }
                        if (doc.contains("body") && doc["body"].is_string()) {
                            body = QString::fromStdString(doc["body"].get<std::string>());
                        } else if (doc.contains("message") && doc["message"].is_string()) {
                            body = QString::fromStdString(doc["message"].get<std::string>());
                        } else if (doc.contains("text") && doc["text"].is_string()) {
                            body = QString::fromStdString(doc["text"].get<std::string>());
                        }
                    } else {
                        body = QString::fromUtf8(bodyClean);
                    }
                } catch (...) {
                    body = QString::fromUtf8(bodyClean);
                }
            }
            if (body.isEmpty()) {
                body = QStringLiteral("任务已完成");
            }

            pushAlert(title, body, QStringLiteral("#0A84FF"));

            const QByteArray resp =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: application/json; charset=utf-8\r\n"
                "Access-Control-Allow-Origin: *\r\n"
                "Content-Length: 11\r\n"
                "Connection: close\r\n\r\n"
                "{\"ok\":true}";
            sock->write(resp);
            sock->flush();
            sock->disconnectFromHost();
        });
        connect(sock, &QTcpSocket::disconnected, sock, [sock, buf]() {
            delete buf;
            sock->deleteLater();
        });
    }
}

void IslandController::pushAlert(const QString& title, const QString& body, const QString& accent)
{
    m_alertQueue.enqueue(AlertItem{title, body, accent, {}, {}, {}, {}, 0});
    if (!m_alertVisible) {
        showNextAlert();
    }
}

void IslandController::pushSystemNotification(const SystemNotification& notif)
{
    // 1. 记录到常驻未读消息列表（最新置顶，最多保留 3 个应用；alert 结束后缩回紧凑态继续提醒）
    const QString key = !notif.processName.isEmpty() ? notif.processName.toLower() : notif.appName.toLower();
    if (!key.isEmpty()) {
        for (int i = m_unreadApps.size() - 1; i >= 0; --i) {
            if (m_unreadApps[i].toMap().value(QStringLiteral("key")).toString() == key) {
                m_unreadApps.removeAt(i);
            }
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("key"), key);
        entry.insert(QStringLiteral("appName"), notif.appName.isEmpty() ? notif.title : notif.appName);
        entry.insert(QStringLiteral("iconUrl"), notif.iconUrl);
        entry.insert(QStringLiteral("accent"), notif.accentColor.isEmpty() ? QStringLiteral("#0A84FF") : notif.accentColor);
        entry.insert(QStringLiteral("processName"), notif.processName);
        entry.insert(QStringLiteral("exePath"), notif.exePath);
        entry.insert(QStringLiteral("hwnd"), notif.hwnd);
        m_unreadApps.prepend(entry);
        while (m_unreadApps.size() > 3) {
            m_unreadApps.removeLast();
        }
        emit unreadChanged();
    }

    // 2. 弹出放大通知横幅（~4.2s 后不点击自动缩回紧凑态继续显示未读）
    m_alertQueue.enqueue(AlertItem{
        notif.title,
        notif.body,
        notif.accentColor.isEmpty() ? QStringLiteral("#0A84FF") : notif.accentColor,
        notif.iconUrl,
        notif.appName,
        notif.processName,
        notif.exePath,
        notif.hwnd,
    });
    if (!m_alertVisible) {
        showNextAlert();
    }
}

QString IslandController::latestUnreadLabel() const
{
    if (m_unreadApps.isEmpty()) {
        return {};
    }
    return m_unreadApps.first().toMap().value(QStringLiteral("appName")).toString();
}

void IslandController::activateAppByInfo(quint64 hwnd, const QString& proc, const QString& exe, const QString& appName)
{
    if (!m_windowManager) {
        return;
    }

    const QString procLower = proc.toLower();
    const bool isWeChat = (procLower == QLatin1String("weixin") || procLower == QLatin1String("wechat"));
    // 1:1 原版 win32-bridge.cs IsDuplicateLoginApp：微信/QQ/企业微信/钉钉绝不重新 ShellExecute（否则会多开新登录窗口！）
    const bool isDupLoginApp = isWeChat
        || procLower == QLatin1String("qq")
        || procLower == QLatin1String("tim")
        || procLower == QLatin1String("wxwork")
        || procLower == QLatin1String("dingtalk");

    // 1. 优先用 TrayHost 直接向托盘消息窗投递左键点击（1:1 原版 pressTray + ClickNow wake=true，微信 4.x / QQ / 飞书藏进托盘秒开）
    if (isDupLoginApp && m_trayHost && !procLower.isEmpty() && m_trayHost->wakeByProcess(procLower)) {
        return;
    }

    // 2. 1:1 原版 WakeApp（Tier1 可见/最小化主窗 → Tier2 微信热键 → Tier3 UIA 点击系统托盘图标）
    if (!procLower.isEmpty() && m_windowManager->wakeAppByProcess(procLower, appName)) {
        return;
    }

    // 3. 兜底再试一次 TrayHost（非 dupLogin 但缩进托盘的软件，如 Clash / 网易云 / Steam）
    if (!isDupLoginApp && m_trayHost && !procLower.isEmpty() && m_trayHost->wakeByProcess(procLower)) {
        return;
    }

    if (hwnd != 0 && !isWeChat) {
        m_windowManager->focusWindow(hwnd);
#ifdef _WIN32
        HWND h = reinterpret_cast<HWND>(static_cast<quintptr>(hwnd));
        if (IsWindow(h) && IsWindowVisible(h) && !IsIconic(h)) {
            return;
        }
#endif
    }

    if (!isDupLoginApp && !exe.isEmpty()) {
        m_windowManager->launchTarget(exe);
    }
}

void IslandController::removeUnreadByProcess(const QString& proc)
{
    if (proc.isEmpty() || m_unreadApps.isEmpty()) {
        return;
    }
    const QString lower = proc.toLower();
    bool removed = false;
    for (int i = m_unreadApps.size() - 1; i >= 0; --i) {
        const QString p = m_unreadApps[i].toMap().value(QStringLiteral("processName")).toString().toLower();
        if (p == lower
            || (p == QLatin1String("weixin") && (lower == QLatin1String("wechat") || lower == QLatin1String("weixin")))
            || (p == QLatin1String("wechat") && (lower == QLatin1String("wechat") || lower == QLatin1String("weixin")))) {
            m_unreadApps.removeAt(i);
            removed = true;
        }
    }
    if (removed) {
        emit unreadChanged();
    }
}

void IslandController::activateCurrentAlert()
{
    const quint64 hwnd = m_alertHwnd;
    const QString proc = m_alertProcessName;
    const QString exe = m_alertExePath;
    const QString appName = m_alertAppName;
    dismissAlert();
    removeUnreadByProcess(proc);
    activateAppByInfo(hwnd, proc, exe, appName);
}

void IslandController::openLatestUnread()
{
    if (m_unreadApps.isEmpty()) {
        return;
    }
    const QVariantMap top = m_unreadApps.takeFirst().toMap();
    emit unreadChanged();
    activateAppByInfo(
        top.value(QStringLiteral("hwnd")).toULongLong(),
        top.value(QStringLiteral("processName")).toString(),
        top.value(QStringLiteral("exePath")).toString(),
        top.value(QStringLiteral("appName")).toString());
}

void IslandController::clearUnread()
{
    if (m_unreadApps.isEmpty()) {
        return;
    }
    m_unreadApps.clear();
    emit unreadChanged();
}

void IslandController::pollForegroundUnread()
{
#ifdef _WIN32
    if (m_unreadApps.isEmpty()) {
        return;
    }
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindow(fg) || IsIconic(fg)) {
        return;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) {
        return;
    }
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) {
        return;
    }
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = static_cast<DWORD>(std::size(buf));
    QString exe;
    if (QueryFullProcessImageNameW(h, 0, buf, &len) && len > 0) {
        exe = QString::fromWCharArray(buf, static_cast<int>(len));
    }
    CloseHandle(h);
    const QString proc = QFileInfo(exe).completeBaseName().toLower();
    if (!proc.isEmpty()) {
        removeUnreadByProcess(proc);
    }
#endif
}

void IslandController::showNextAlert()
{
    if (m_alertQueue.isEmpty()) {
        if (m_alertVisible) {
            m_alertVisible = false;
            emit alertChanged();
        }
        return;
    }
    const AlertItem item = m_alertQueue.dequeue();
    m_alertTitle = item.title;
    m_alertBody = item.body;
    m_alertAccent = item.accent;
    m_alertIconUrl = item.iconUrl;
    m_alertAppName = item.appName;
    m_alertProcessName = item.processName;
    m_alertExePath = item.exePath;
    m_alertHwnd = item.hwnd;
    m_alertVisible = true;
    // 较长消息停留 5.5 秒，短消息 4.2 秒
    m_alertTimer.setInterval(item.body.size() > 22 ? 5500 : 4200);
    m_alertTimer.start();
    emit alertChanged();
}

void IslandController::dismissAlert()
{
    m_alertTimer.stop();
    if (!m_alertQueue.isEmpty()) {
        showNextAlert();
        return;
    }
    if (m_alertVisible) {
        m_alertVisible = false;
        emit alertChanged();
    }
}

void IslandController::addShelfPath(const QString& rawPath)
{
    QString path = rawPath.trimmed();
    if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        path = QUrl(path).toLocalFile();
    }
    QFileInfo fi(path);
    if (!fi.exists()) {
        return;
    }
    const QString nativePath = QDir::toNativeSeparators(fi.absoluteFilePath());
    for (const auto& existing : m_shelfItems) {
        if (existing.toMap().value(QStringLiteral("path")).toString().compare(nativePath, Qt::CaseInsensitive) == 0) {
            return;
        }
    }

    const QByteArray b64 = nativePath.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QVariantMap item;
    item.insert(QStringLiteral("name"), fi.fileName());
    item.insert(QStringLiteral("path"), nativePath);
    item.insert(QStringLiteral("isDir"), fi.isDir());
    item.insert(QStringLiteral("iconUrl"),
                fi.isDir()
                    ? QStringLiteral("image://appicon/builtin/folder")
                    : QStringLiteral("image://appicon/file/%1").arg(QString::fromLatin1(b64)));
    m_shelfItems.prepend(std::move(item));
    emit shelfChanged();
    pushAlert(QStringLiteral("已暂存到文件架"), fi.fileName(), QStringLiteral("#30D158"));
}

void IslandController::removeShelfIndex(int index)
{
    if (index < 0 || index >= m_shelfItems.size()) {
        return;
    }
    m_shelfItems.removeAt(index);
    emit shelfChanged();
}

void IslandController::clearShelf()
{
    if (m_shelfItems.isEmpty()) {
        return;
    }
    m_shelfItems.clear();
    emit shelfChanged();
}

void IslandController::openShelfItem(const QString& path) const
{
    if (m_windowManager) {
        m_windowManager->openPath(path);
    }
}

void IslandController::revealShelfItem(const QString& path) const
{
    if (m_windowManager) {
        m_windowManager->revealInExplorer(path);
    }
}

} // namespace macglass
