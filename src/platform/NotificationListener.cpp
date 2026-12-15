#include "platform/NotificationListener.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QUrl>
#include <QXmlStreamReader>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace macglass {

namespace {

struct KnownAppMeta {
    QString name;
    QString accent;
    QString processHint;
};

QString resolveKnownFolderAumid(const QString& aumid)
{
    // 形如 {6D809377-6AF0-444B-8957-A3773F02200E}\Tencent\Weixin\Weixin.exe
    static const QRegularExpression kGuidRe(
        QStringLiteral("^\\{([0-9A-Fa-f-]+)\\}[\\\\/](.+)$"));
    const auto m = kGuidRe.match(aumid);
    if (!m.hasMatch()) {
        return {};
    }
    const QString guid = m.captured(1).toUpper();
    const QString rel = m.captured(2);

    static const QHash<QString, QString> kFolders = {
        {QStringLiteral("1AC14E77-02E7-4E5D-B744-2EB1AE5198B7"),
         QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"))).filePath(QStringLiteral("System32"))},
        {QStringLiteral("D65231B0-B2F1-4857-A4CE-A8E7C6EA7D27"),
         QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"))).filePath(QStringLiteral("SysWOW64"))},
        {QStringLiteral("F38BF404-1D43-42F2-9305-67DE0B28FC23"),
         qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"))},
        {QStringLiteral("6D809377-6AF0-444B-8957-A3773F02200E"),
         qEnvironmentVariable("ProgramW6432", qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files")))},
        {QStringLiteral("905E63B6-C1BF-494E-B29C-65B732D3D21A"),
         qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"))},
        {QStringLiteral("7C5A40EF-A0FB-4BFC-874A-C0F2E0B9FA8E"),
         qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"))},
        {QStringLiteral("F1B32785-6FBA-4FCF-9D55-7B8E7F157091"),
         qEnvironmentVariable("LOCALAPPDATA")},
        {QStringLiteral("3EB685DB-65F9-4CF6-A03A-E3EF65729F3D"),
         qEnvironmentVariable("APPDATA")},
        {QStringLiteral("5CD7AEE2-2219-4A67-B85D-6C9CE15660CB"),
         QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(QStringLiteral("Programs"))},
        {QStringLiteral("62AB5D82-FDC1-4DC3-A9DD-070D1D495D97"),
         qEnvironmentVariable("ProgramData", QStringLiteral("C:/ProgramData"))},
    };

    const QString base = kFolders.value(guid);
    if (base.isEmpty()) {
        return {};
    }
    const QString full = QDir::toNativeSeparators(QDir(base).filePath(rel));
    return QFileInfo::exists(full) ? full : QString();
}

KnownAppMeta identifyAppFromAumid(const QString& aumid, const QString& exePath)
{
    const QString hay = (aumid + QLatin1Char(' ') + exePath).toLower();
    if (hay.contains(QLatin1String("weixin")) || hay.contains(QLatin1String("wechat"))) {
        if (hay.contains(QLatin1String("wxwork")) || hay.contains(QLatin1String("wecom"))) {
            return {QStringLiteral("企业微信"), QStringLiteral("#2B7EF2"), QStringLiteral("wxwork")};
        }
        return {QStringLiteral("微信"), QStringLiteral("#07C160"), QStringLiteral("weixin")};
    }
    if (hay.contains(QLatin1String("tencent.qq")) || hay.contains(QLatin1String("\\qq.exe"))
        || hay.contains(QLatin1String("qqnt")) || hay.endsWith(QLatin1String("qq"))) {
        return {QStringLiteral("QQ"), QStringLiteral("#12B7F5"), QStringLiteral("qq")};
    }
    if (hay.contains(QLatin1String("feishu")) || hay.contains(QLatin1String("lark"))) {
        return {QStringLiteral("飞书"), QStringLiteral("#3370FF"), QStringLiteral("feishu")};
    }
    if (hay.contains(QLatin1String("dingtalk"))) {
        return {QStringLiteral("钉钉"), QStringLiteral("#0089FF"), QStringLiteral("dingtalk")};
    }
    if (hay.contains(QLatin1String("telegram"))) {
        return {QStringLiteral("Telegram"), QStringLiteral("#229ED9"), QStringLiteral("telegram")};
    }
    if (hay.contains(QLatin1String("discord"))) {
        return {QStringLiteral("Discord"), QStringLiteral("#5865F2"), QStringLiteral("discord")};
    }
    if (hay.contains(QLatin1String("slack"))) {
        return {QStringLiteral("Slack"), QStringLiteral("#4A154B"), QStringLiteral("slack")};
    }
    if (hay.contains(QLatin1String("msedge"))) {
        return {QStringLiteral("Edge"), QStringLiteral("#0A84FF"), QStringLiteral("msedge")};
    }
    if (hay.contains(QLatin1String("chrome"))) {
        return {QStringLiteral("Chrome"), QStringLiteral("#0A84FF"), QStringLiteral("chrome")};
    }
    if (hay.contains(QLatin1String("cloudmusic"))) {
        return {QStringLiteral("网易云音乐"), QStringLiteral("#E60026"), QStringLiteral("cloudmusic")};
    }
    if (hay.contains(QLatin1String("outlook")) || hay.contains(QLatin1String("mail"))) {
        return {QStringLiteral("邮件"), QStringLiteral("#0A84FF"), QStringLiteral("outlook")};
    }
    if (hay.contains(QLatin1String("windows.systemtoast")) || hay.contains(QLatin1String("microsoft.windows"))) {
        return {QStringLiteral("系统通知"), QStringLiteral("#0A84FF"), QString()};
    }

    if (!exePath.isEmpty()) {
        const QString base = QFileInfo(exePath).completeBaseName();
        if (!base.isEmpty()) {
            return {base, QStringLiteral("#0A84FF"), base.toLower()};
        }
    }

    QString fallback = aumid;
    const int bang = fallback.indexOf(QLatin1Char('!'));
    if (bang > 0) {
        fallback = fallback.left(bang);
    }
    const int slash = std::max(fallback.lastIndexOf(QLatin1Char('\\')), fallback.lastIndexOf(QLatin1Char('/')));
    if (slash >= 0) {
        fallback = fallback.mid(slash + 1);
    }
    if (fallback.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
        fallback.chop(4);
    }
    if (fallback.isEmpty()) {
        fallback = QStringLiteral("系统通知");
    }
    return {fallback, QStringLiteral("#0A84FF"), fallback.toLower()};
}

QString resolveLocalImageUrl(const QString& rawSrc, const QString& aumid)
{
    if (rawSrc.isEmpty()) {
        return {};
    }
    QString localPath;
    if (rawSrc.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        localPath = QUrl(rawSrc).toLocalFile();
    } else if (rawSrc.size() >= 3 && rawSrc[1] == QLatin1Char(':')
               && (rawSrc[2] == QLatin1Char('\\') || rawSrc[2] == QLatin1Char('/'))) {
        localPath = rawSrc;
    } else if (rawSrc.startsWith(QLatin1String("ms-appdata:///"), Qt::CaseInsensitive)) {
        const int bang = aumid.indexOf(QLatin1Char('!'));
        if (bang > 0) {
            const QString pkgFamily = aumid.left(bang);
            const QString rest = rawSrc.mid(14);
            const int slash = rest.indexOf(QLatin1Char('/'));
            if (slash > 0) {
                const QString where = rest.left(slash).toLower();
                const QString sub = QUrl::fromPercentEncoding(rest.mid(slash + 1).toUtf8());
                QString folder;
                if (where == QLatin1String("local")) folder = QStringLiteral("LocalState");
                else if (where == QLatin1String("roaming")) folder = QStringLiteral("RoamingState");
                else if (where == QLatin1String("temp")) folder = QStringLiteral("TempState");
                if (!folder.isEmpty()) {
                    localPath = QDir(qEnvironmentVariable("LOCALAPPDATA"))
                                    .filePath(QStringLiteral("Packages/%1/%2/%3").arg(pkgFamily, folder, sub));
                }
            }
        }
    }
    if (localPath.isEmpty()) {
        return {};
    }
    const QFileInfo fi(localPath);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0 || fi.size() > 15 * 1024 * 1024) {
        return {};
    }
    return QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
}

void parseToastPayload(const QByteArray& payload, const QString& aumid,
                       QString& outTitle, QString& outBody, QString& outAvatarUrl)
{
    if (payload.isEmpty()) {
        return;
    }
    QStringList texts;
    QString fallbackImg;

    QXmlStreamReader xml(payload);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) {
            continue;
        }
        const QString tag = xml.name().toString().toLower();
        if (tag == QLatin1String("text")) {
            const QString placement = xml.attributes().value(QLatin1String("placement")).toString().toLower();
            const QString txt = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            if (!txt.isEmpty() && placement != QLatin1String("attribution")) {
                texts.push_back(txt);
            }
        } else if (tag == QLatin1String("image")) {
            const QString src = xml.attributes().value(QLatin1String("src")).toString();
            const QString placement = xml.attributes().value(QLatin1String("placement")).toString().toLower();
            const QString resolved = resolveLocalImageUrl(src, aumid);
            if (!resolved.isEmpty()) {
                if (placement == QLatin1String("applogooverride") && outAvatarUrl.isEmpty()) {
                    outAvatarUrl = resolved;
                } else if (fallbackImg.isEmpty()) {
                    fallbackImg = resolved;
                }
            }
        }
    }

    if (outAvatarUrl.isEmpty()) {
        outAvatarUrl = fallbackImg;
    }
    if (!texts.isEmpty()) {
        outTitle = texts.first();
        if (texts.size() > 1) {
            outBody = texts.mid(1).join(QStringLiteral(" "));
        }
    }
}

QString makeExeIconUrl(const QString& exePath)
{
    if (exePath.isEmpty()) {
        return {};
    }
    const QByteArray encoded = exePath.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("image://appicon/exe/") + QString::fromLatin1(encoded);
}

#ifdef _WIN32
constexpr wchar_t kShellHookClass[] = L"MacGlassShellHookWindowClass";
constexpr WPARAM kHshellFlash = 0x8006; // HSHELL_REDRAW | HSHELL_HIGHBIT

NotificationListener* g_activeListener = nullptr;
UINT g_shellHookMsg = 0;

LRESULT CALLBACK shellHookWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_shellHookMsg != 0 && msg == g_shellHookMsg && wp == kHshellFlash && g_activeListener && lp != 0) {
        const quint64 flashHwnd = static_cast<quint64>(static_cast<uintptr_t>(lp));
        QMetaObject::invokeMethod(
            g_activeListener,
            "handleShellFlash",
            Qt::QueuedConnection,
            Q_ARG(quint64, flashHwnd));
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

QString queryExePathForPid(DWORD pid)
{
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = static_cast<DWORD>(std::size(buf));
    QString out;
    if (QueryFullProcessImageNameW(h, 0, buf, &len) && len > 0) {
        out = QString::fromWCharArray(buf, static_cast<int>(len));
    }
    CloseHandle(h);
    return out;
}
#endif

} // namespace

NotificationListener::NotificationListener(QObject* parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("macglass_wpndb_%1").arg(reinterpret_cast<quintptr>(this)))
{
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    m_dbDir = QDir(localAppData).filePath(QStringLiteral("Microsoft/Windows/Notifications"));
    m_dbPath = QDir(m_dbDir).filePath(QStringLiteral("wpndatabase.db"));

    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(120);
    connect(&m_debounceTimer, &QTimer::timeout, this, &NotificationListener::pollDatabase);

    // 兜底轮询（WAL 写入有时不触发目录变更事件）
    m_fallbackTimer.setInterval(1200);
    connect(&m_fallbackTimer, &QTimer::timeout, this, &NotificationListener::pollDatabase);

    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &NotificationListener::schedulePoll);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &NotificationListener::schedulePoll);
}

NotificationListener::~NotificationListener()
{
    stop();
}

void NotificationListener::start()
{
    if (m_running) {
        return;
    }
    m_running = true;

    if (QDir(m_dbDir).exists()) {
        m_watcher.addPath(m_dbDir);
    }
    if (QFile::exists(m_dbPath)) {
        m_watcher.addPath(m_dbPath);
    }
    const QString walPath = m_dbPath + QStringLiteral("-wal");
    if (QFile::exists(walPath)) {
        m_watcher.addPath(walPath);
    }

    // 首次读取仅记录当前最大 Order，不把历史通知全弹一遍
    pollDatabase();
    m_fallbackTimer.start();
    startShellHook();
}

void NotificationListener::stop()
{
    m_running = false;
    stopShellHook();
    m_debounceTimer.stop();
    m_fallbackTimer.stop();
    if (!m_watcher.files().isEmpty()) {
        m_watcher.removePaths(m_watcher.files());
    }
    if (!m_watcher.directories().isEmpty()) {
        m_watcher.removePaths(m_watcher.directories());
    }
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

void NotificationListener::schedulePoll()
{
    if (!m_running) {
        return;
    }
    m_debounceTimer.start();
}

void NotificationListener::pollDatabase()
{
    if (!m_running || !QFile::exists(m_dbPath)) {
        return;
    }

    // 若 -wal 文件刚被 Windows 创建，补挂监听
    const QString walPath = m_dbPath + QStringLiteral("-wal");
    if (QFile::exists(walPath) && !m_watcher.files().contains(walPath)) {
        m_watcher.addPath(walPath);
    }

    QList<SystemNotification> arrived;
    {
        QSqlDatabase db;
        if (QSqlDatabase::contains(m_connectionName)) {
            db = QSqlDatabase::database(m_connectionName);
        } else {
            db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
            db.setDatabaseName(m_dbPath);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=400"));
        }

        if (!db.isOpen() && !db.open()) {
            return;
        }

        QSqlQuery q(db);
        const bool ok = q.exec(QStringLiteral(
            "SELECT n.\"Order\", h.PrimaryId, n.Payload, "
            "(n.ArrivalTime / 10000 - 11644473600000) "
            "FROM Notification n "
            "JOIN NotificationHandler h ON h.RecordId = n.HandlerId "
            "WHERE n.Type = 'toast' "
            "ORDER BY n.\"Order\" DESC LIMIT 25"));

        if (!ok) {
            db.close();
            return;
        }

        qint64 maxOrder = m_lastSeenOrder;
        while (q.next()) {
            const qint64 ord = q.value(0).toLongLong();
            if (ord > maxOrder) {
                maxOrder = ord;
            }
            if (!m_initialized || ord <= m_lastSeenOrder) {
                continue;
            }

            const QString aumid = q.value(1).toString();
            const QByteArray payload = q.value(2).toByteArray();
            const qint64 ts = q.value(3).toLongLong();

            // 忽略自身通知
            if (aumid.contains(QLatin1String("MacGlass"), Qt::CaseInsensitive)) {
                continue;
            }

            const QString exePath = resolveKnownFolderAumid(aumid);
            const KnownAppMeta meta = identifyAppFromAumid(aumid, exePath);

            QString title;
            QString body;
            QString avatarUrl;
            parseToastPayload(payload, aumid, title, body, avatarUrl);

            if (title.isEmpty() && body.isEmpty()) {
                continue;
            }
            if (title.isEmpty()) {
                title = meta.name;
            }
            if (body.isEmpty()) {
                body = QStringLiteral("收到一条新消息");
            }

            SystemNotification notif;
            notif.orderId = ord;
            notif.aumid = aumid;
            notif.appName = meta.name;
            notif.title = title;
            notif.body = body;
            notif.accentColor = meta.accent;
            notif.iconUrl = !avatarUrl.isEmpty() ? avatarUrl : makeExeIconUrl(exePath);
            notif.processName = meta.processHint;
            notif.exePath = exePath;
            notif.timestampMs = ts;
            arrived.push_back(std::move(notif));
        }

        if (!m_initialized) {
            m_lastSeenOrder = maxOrder;
            m_initialized = true;
        } else if (maxOrder > m_lastSeenOrder) {
            m_lastSeenOrder = maxOrder;
        }
    }

    // 按时间正序推送新通知
    std::reverse(arrived.begin(), arrived.end());
    for (const auto& notif : arrived) {
        emit notificationArrived(notif);
    }
}

void NotificationListener::startShellHook()
{
#ifdef _WIN32
    if (m_shellHookHwnd) {
        return;
    }
    static bool clsRegistered = false;
    if (!clsRegistered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = shellHookWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kShellHookClass;
        RegisterClassExW(&wc);
        clsRegistered = true;
    }

    HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kShellHookClass, L"", WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) {
        return;
    }

    m_shellHookMsg = RegisterWindowMessageW(L"SHELLHOOK");
    g_shellHookMsg = m_shellHookMsg;
    g_activeListener = this;
    if (RegisterShellHookWindow(hwnd)) {
        m_shellHookHwnd = hwnd;
    } else {
        g_activeListener = nullptr;
        DestroyWindow(hwnd);
    }
#endif
}

void NotificationListener::stopShellHook()
{
#ifdef _WIN32
    if (g_activeListener == this) {
        g_activeListener = nullptr;
    }
    if (m_shellHookHwnd) {
        HWND hwnd = static_cast<HWND>(m_shellHookHwnd);
        DeregisterShellHookWindow(hwnd);
        DestroyWindow(hwnd);
        m_shellHookHwnd = nullptr;
    }
#endif
}

void NotificationListener::handleShellFlash(quint64 hwndVal)
{
#ifdef _WIN32
    if (!m_running || hwndVal == 0) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(static_cast<quintptr>(hwndVal));
    if (!IsWindow(hwnd)) {
        return;
    }
    // 如果该窗口已经在前台且未最小化，不需要弹提醒
    if (GetForegroundWindow() == hwnd && !IsIconic(hwnd)) {
        return;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) {
        return;
    }

    const QString exePath = queryExePathForPid(pid);
    const QString procBase = QFileInfo(exePath).completeBaseName().toLower();
    if (procBase.isEmpty()) {
        return;
    }

    // 同一进程 5 秒冷却，防止 FlashWindowEx 连续闪烁多次刷屏
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 lastMs = m_flashCooldown.value(procBase, 0);
    if (now - lastMs < 5000) {
        return;
    }
    m_flashCooldown.insert(procBase, now);

    const KnownAppMeta meta = identifyAppFromAumid(procBase, exePath);

    SystemNotification notif;
    notif.hwnd = hwndVal;
    notif.appName = meta.name;
    notif.title = meta.name;
    notif.body = QStringLiteral("收到新消息");
    notif.accentColor = meta.accent;
    notif.iconUrl = makeExeIconUrl(exePath);
    notif.processName = meta.processHint.isEmpty() ? procBase : meta.processHint;
    notif.exePath = exePath;
    notif.timestampMs = now;
    emit notificationArrived(notif);
#else
    Q_UNUSED(hwndVal);
#endif
}

} // namespace macglass
