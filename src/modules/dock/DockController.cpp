#include "modules/dock/DockController.h"
#include "platform/AppIconProvider.h"
#include "platform/WindowThumbnailProvider.h"

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#endif

namespace macglass {

DockController::DockController(SettingsStore* settings, WindowManager* windowManager,
                               TaskbarManager* taskbarManager, TrayHost* trayHost,
                               ForegroundMonitor* foregroundMonitor,
                               QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_windowManager(windowManager)
    , m_taskbarManager(taskbarManager)
    , m_trayHost(trayHost)
    , m_foregroundMonitor(foregroundMonitor)
{
    connect(m_settings, &SettingsStore::pinnedAppsChanged, this, &DockController::refreshNow);
    if (m_trayHost) {
        connect(m_trayHost, &TrayHost::iconsChanged, this, &DockController::refreshNow);
    }
    if (m_foregroundMonitor) {
        connect(m_foregroundMonitor, &ForegroundMonitor::stateChanged, this, [this]() {
            const bool fs = m_foregroundMonitor->fullscreenOrMaximized();
            const bool gfs = m_foregroundMonitor->gameFullscreen();
            if (fs != m_foregroundFullscreen || gfs != m_gameFullscreen) {
                m_foregroundFullscreen = fs;
                m_gameFullscreen = gfs;
                emit foregroundFullscreenChanged();
            }
        });
        m_foregroundFullscreen = m_foregroundMonitor->fullscreenOrMaximized();
        m_gameFullscreen = m_foregroundMonitor->gameFullscreen();
    }
    auto syncTaskbarAndTray = [this]() {
        if (!m_settings) {
            return;
        }
        const bool hideNative = m_settings->hideWindowsTaskbar();
        if (!hideNative && m_trayHost) {
            // 显示 Windows 原生任务栏前，先让假 Shell_TrayWnd 退让到底层，避免与 Win11 托盘溢出窗口死锁
            m_trayHost->setInterceptEnabled(false);
        }
        if (m_taskbarManager) {
            m_taskbarManager->setHidden(hideNative);
        }
        if (hideNative && m_trayHost) {
            m_trayHost->setInterceptEnabled(true);
        }
    };
    connect(m_settings, &SettingsStore::settingsChanged, this, syncTaskbarAndTray);
    syncTaskbarAndTray();

    m_pollTimer.setInterval(1000);
    connect(&m_pollTimer, &QTimer::timeout, this, &DockController::refreshNow);
    m_pollTimer.start();

    refreshNow();
}

QString DockController::makeExeIconUrl(const QString& exePath)
{
    const QByteArray encoded = exePath.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("image://appicon/exe/%1").arg(QString::fromLatin1(encoded));
}

QString DockController::makeBuiltinIconUrl(const QString& iconKey)
{
    return QStringLiteral("image://appicon/builtin/%1").arg(iconKey);
}

QString DockController::displayNameForWindow(const NativeWindowInfo& win)
{
    static const QHash<QString, QString> kFriendlyNames = {
        {QStringLiteral("weixin"), QStringLiteral("微信")},
        {QStringLiteral("wechat"), QStringLiteral("微信")},
        {QStringLiteral("qq"), QStringLiteral("QQ")},
        {QStringLiteral("feishu"), QStringLiteral("飞书")},
        {QStringLiteral("dingtalk"), QStringLiteral("钉钉")},
        {QStringLiteral("cloudmusic"), QStringLiteral("网易云音乐")},
        {QStringLiteral("qqmusic"), QStringLiteral("QQ音乐")},
        {QStringLiteral("clash-verge"), QStringLiteral("Clash Verge")},
        {QStringLiteral("chrome"), QStringLiteral("Chrome")},
        {QStringLiteral("msedge"), QStringLiteral("Edge")},
        {QStringLiteral("code"), QStringLiteral("VS Code")},
        {QStringLiteral("windowsterminal"), QStringLiteral("终端")},
    };
    const auto it = kFriendlyNames.constFind(win.processName.toLower());
    if (it != kFriendlyNames.constEnd()) {
        return *it;
    }
    if (!win.exePath.isEmpty()) {
        const QString base = QFileInfo(win.exePath).completeBaseName();
        if (!base.isEmpty()) {
            return base;
        }
    }
    return win.title;
}

void DockController::refreshNow()
{
    if (!m_windowManager || !m_settings) {
        return;
    }

    const QVector<NativeWindowInfo> windows = m_windowManager->enumerateWindows();

    // 按进程名归类窗口，同时构建悬停预览窗口列表并轻量刷新前台窗口缩略图缓存
    QHash<QString, QVector<NativeWindowInfo>> byProc;
    QHash<QString, QVariantList> nextByProc;
    QSet<quint64> aliveHwnds;
    ++m_thumbTickCounter;
    for (const auto& w : windows) {
        byProc[w.processName].push_back(w);
        aliveHwnds.insert(w.hwnd);

        QVariantMap winItem;
        winItem.insert(QStringLiteral("hwnd"), w.hwnd);
        winItem.insert(QStringLiteral("title"), w.title);
        winItem.insert(QStringLiteral("isMinimized"), w.isMinimized);
        winItem.insert(QStringLiteral("isForeground"), w.isForeground);
        winItem.insert(QStringLiteral("iconUrl"), makeExeIconUrl(w.exePath));
        nextByProc[w.processName].push_back(std::move(winItem));

        // 为前景窗口或尚未缓存的可见窗口预先截取缩略图（这样最小化后立刻有真实画面）
        if (!w.isMinimized && (w.isForeground || !WindowThumbnailProvider::hasCachedThumbnail(w.hwnd))) {
            WindowThumbnailProvider::captureAndCache(w.hwnd, 320);
        }
    }
    m_windowsByProcess = std::move(nextByProc);
    WindowThumbnailProvider::pruneStaleThumbnails(aliveHwnds);

    // 1. 左区：固定应用
    QVariantList nextPinned;
    QSet<QString> matchedProcs;
    for (const auto& app : m_settings->pinnedApps()) {
        const QString matchKey = !app.processMatch.isEmpty()
            ? app.processMatch.toLower()
            : (!app.target.startsWith(QLatin1String("__"))
                   ? QFileInfo(app.target).completeBaseName().toLower()
                   : QString());
        bool running = false;
        quint64 activeHwnd = 0;
        QString matchedExe;

        if (!matchKey.isEmpty() && byProc.contains(matchKey)) {
            const auto& procWins = byProc[matchKey];
            running = !procWins.isEmpty();
            matchedProcs.insert(matchKey);
            for (const auto& w : procWins) {
                if (matchedExe.isEmpty()) {
                    matchedExe = w.exePath;
                }
                if (w.isForeground || (!w.isMinimized && activeHwnd == 0)) {
                    activeHwnd = w.hwnd;
                }
            }
            if (activeHwnd == 0 && !procWins.isEmpty()) {
                activeHwnd = procWins.first().hwnd;
            }
        }
        // 若应用已缩进系统托盘（无可见窗口），同样点亮运行小圆点（1:1 原版 matchingTray）
        if (!running && m_trayHost && !matchKey.isEmpty() && m_trayHost->hasProcess(matchKey)) {
            running = true;
            matchedProcs.insert(matchKey);
        }

        QString iconUrl;
        bool useJail = false;
        if (!app.icon.isEmpty() && !app.icon.contains(QLatin1Char('/')) && !app.icon.contains(QLatin1Char('\\'))) {
            iconUrl = makeBuiltinIconUrl(app.icon);
        } else if (!matchedExe.isEmpty()) {
            iconUrl = makeExeIconUrl(matchedExe);
            useJail = (AppIconProvider::classifyExeIcon(matchedExe) == AppIconProvider::IconShapeKind::Jail);
        } else if (QFileInfo::exists(app.target)) {
            iconUrl = makeExeIconUrl(app.target);
            useJail = (AppIconProvider::classifyExeIcon(app.target) == AppIconProvider::IconShapeKind::Jail);
        } else {
            iconUrl = makeBuiltinIconUrl(QStringLiteral("finder"));
        }

        QVariantMap item;
        item.insert(QStringLiteral("id"), app.id);
        item.insert(QStringLiteral("name"), app.name);
        item.insert(QStringLiteral("target"), app.target);
        item.insert(QStringLiteral("processName"), matchKey);
        item.insert(QStringLiteral("exePath"), matchedExe);
        item.insert(QStringLiteral("iconUrl"), iconUrl);
        item.insert(QStringLiteral("useJail"), useJail);
        item.insert(QStringLiteral("running"), running);
        item.insert(QStringLiteral("hwnd"), activeHwnd);
        item.insert(QStringLiteral("isVirtual"), app.target.startsWith(QLatin1String("__")));
        nextPinned.push_back(std::move(item));
    }

    // 2. 中区：未固定的正在运行应用（按进程聚合，按首次出现顺序固定排列，不随窗口 Z-order 跳动）
    QVariantList nextRunning;
    QSet<QString> addedRunning;
    for (const auto& w : windows) {
        if (matchedProcs.contains(w.processName) || addedRunning.contains(w.processName)) {
            continue;
        }
        addedRunning.insert(w.processName);
        if (!m_runningOrder.contains(w.processName)) {
            m_runningOrder.insert(w.processName, ++m_runningSeq);
        }

        const auto& procWins = byProc[w.processName];
        quint64 bestHwnd = w.hwnd;
        for (const auto& candidate : procWins) {
            if (candidate.isForeground) {
                bestHwnd = candidate.hwnd;
                break;
            }
            if (!candidate.isMinimized) {
                bestHwnd = candidate.hwnd;
            }
        }

        QVariantMap item;
        item.insert(QStringLiteral("id"), QStringLiteral("run:%1").arg(w.processName));
        item.insert(QStringLiteral("name"), displayNameForWindow(w));
        item.insert(QStringLiteral("title"), w.title);
        item.insert(QStringLiteral("processName"), w.processName);
        item.insert(QStringLiteral("exePath"), w.exePath);
        item.insert(QStringLiteral("iconUrl"), makeExeIconUrl(w.exePath));
        item.insert(QStringLiteral("useJail"), AppIconProvider::classifyExeIcon(w.exePath) == AppIconProvider::IconShapeKind::Jail);
        item.insert(QStringLiteral("running"), true);
        item.insert(QStringLiteral("hwnd"), bestHwnd);
        nextRunning.push_back(std::move(item));
    }
    // 清理已退出进程记录，确保重新打开时排在最右侧（与 macOS 一致）
    for (auto it = m_runningOrder.begin(); it != m_runningOrder.end(); ) {
        if (!addedRunning.contains(it.key())) {
            it = m_runningOrder.erase(it);
        } else {
            ++it;
        }
    }
    std::sort(nextRunning.begin(), nextRunning.end(), [this](const QVariant& a, const QVariant& b) {
        const auto pa = a.toMap().value(QStringLiteral("processName")).toString();
        const auto pb = b.toMap().value(QStringLiteral("processName")).toString();
        return m_runningOrder.value(pa) < m_runningOrder.value(pb);
    });

    // 3. 右区：最小化的窗口（按最小化先后顺序排列，新最小化的接在最右侧）
    QVariantList nextMinimized;
    QSet<quint64> liveMinHwnds;
    for (const auto& w : windows) {
        if (!w.isMinimized) {
            continue;
        }
        liveMinHwnds.insert(w.hwnd);
        if (!m_minOrder.contains(w.hwnd)) {
            m_minOrder.insert(w.hwnd, ++m_minSeq);
        }
        QVariantMap item;
        item.insert(QStringLiteral("id"), QStringLiteral("min:%1").arg(w.hwnd));
        item.insert(QStringLiteral("name"), w.title);
        item.insert(QStringLiteral("processName"), w.processName);
        item.insert(QStringLiteral("exePath"), w.exePath);
        item.insert(QStringLiteral("iconUrl"), makeExeIconUrl(w.exePath));
        item.insert(QStringLiteral("thumbUrl"),
                    WindowThumbnailProvider::hasCachedThumbnail(w.hwnd)
                        ? QStringLiteral("image://winthumb/%1").arg(w.hwnd)
                        : QString());
        item.insert(QStringLiteral("useJail"), AppIconProvider::classifyExeIcon(w.exePath) == AppIconProvider::IconShapeKind::Jail);
        item.insert(QStringLiteral("hwnd"), w.hwnd);
        nextMinimized.push_back(std::move(item));
    }
    for (auto it = m_minOrder.begin(); it != m_minOrder.end(); ) {
        if (!liveMinHwnds.contains(it.key())) {
            it = m_minOrder.erase(it);
        } else {
            ++it;
        }
    }
    std::sort(nextMinimized.begin(), nextMinimized.end(), [this](const QVariant& a, const QVariant& b) {
        const auto ha = a.toMap().value(QStringLiteral("hwnd")).toULongLong();
        const auto hb = b.toMap().value(QStringLiteral("hwnd")).toULongLong();
        return m_minOrder.value(ha) < m_minOrder.value(hb);
    });

    // 生成轻量指纹避免无变化时触发 QML 反复重绘
    QString fp;
    for (const auto& v : nextPinned) {
        const auto m = v.toMap();
        fp += m.value("id").toString() + (m.value("running").toBool() ? "1" : "0") + ";";
    }
    fp += "|";
    for (const auto& v : nextRunning) {
        const auto m = v.toMap();
        fp += m.value("processName").toString() + ":" + QString::number(m.value("hwnd").toULongLong()) + ";";
    }
    fp += "|";
    for (const auto& v : nextMinimized) {
        const auto m = v.toMap();
        fp += QString::number(m.value("hwnd").toULongLong()) + ";";
    }

    if (fp != m_lastFingerprint) {
        m_lastFingerprint = fp;
        m_pinnedItems = std::move(nextPinned);
        m_runningItems = std::move(nextRunning);
        m_minimizedItems = std::move(nextMinimized);
        emit dockItemsChanged();
    }

    const qint64 binCount = m_windowManager->recycleBinItemCount();
    if (binCount != m_recycleCount) {
        m_recycleCount = binCount;
        emit recycleCountChanged();
    }

    if (!m_foregroundMonitor) {
        const bool fs = m_windowManager->isForegroundFullscreen();
        if (fs != m_foregroundFullscreen) {
            m_foregroundFullscreen = fs;
            emit foregroundFullscreenChanged();
        }
    }
}

void DockController::activatePinned(const QString& id, const QString& target, quint64 hwnd)
{
    if (target.startsWith(QLatin1String("__"))) {
        emit virtualTargetTriggered(target);
        return;
    }
    if (hwnd != 0 && m_windowManager->focusWindow(hwnd)) {
        return;
    }
    // 优先通过 TrayHost 唤醒藏进系统托盘的应用（如微信 4.x / QQ / 飞书 / Clash，不重复启动多开登录窗）
    if (m_trayHost) {
        QString proc;
        for (const auto& app : m_settings->pinnedApps()) {
            if (app.id == id) {
                proc = app.processMatch.toLower();
                break;
            }
        }
        if (proc.isEmpty()) {
            proc = QFileInfo(target).completeBaseName().toLower();
        }
        if (!proc.isEmpty() && m_trayHost->wakeByProcess(proc)) {
            QTimer::singleShot(300, this, &DockController::refreshNow);
            return;
        }
    }
    m_windowManager->launchTarget(target);
    QTimer::singleShot(800, this, &DockController::refreshNow);
}

void DockController::activateWindow(quint64 hwnd)
{
    if (hwnd != 0) {
        m_windowManager->focusWindow(hwnd);
        QTimer::singleShot(300, this, &DockController::refreshNow);
    }
}

void DockController::launchNewWindow(const QString& target)
{
    m_windowManager->launchTarget(target);
    QTimer::singleShot(800, this, &DockController::refreshNow);
}

void DockController::minimizeWindow(quint64 hwnd)
{
    m_windowManager->minimizeWindow(hwnd);
    QTimer::singleShot(300, this, &DockController::refreshNow);
}

void DockController::closeWindow(quint64 hwnd)
{
    m_windowManager->closeWindow(hwnd);
    QTimer::singleShot(400, this, &DockController::refreshNow);
}

void DockController::pinRunningApp(const QString& name, const QString& processName, const QString& exePath)
{
    if (exePath.isEmpty()) {
        return;
    }
    PinnedAppItem item;
    item.id = QStringLiteral("pin-%1").arg(processName.toLower());
    item.name = name;
    item.icon = exePath;
    item.target = exePath;
    item.processMatch = processName.toLower();
    m_settings->pinApp(item);
}

QString DockController::pinDroppedPath(const QString& rawPath)
{
    QString path = rawPath.trimmed();
    if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        path = QUrl(path).toLocalFile();
    }
    QFileInfo fi(path);
    if (!fi.exists()) {
        return {};
    }

    QString displayName = fi.completeBaseName();
    QString targetPath = QDir::toNativeSeparators(fi.absoluteFilePath());
    QString processMatch;

#ifdef _WIN32
    // 若拖入的是桌面/开始菜单快捷方式 (.lnk)，原生 COM 解析其真实目标 .exe
    if (fi.suffix().compare(QLatin1String("lnk"), Qt::CaseInsensitive) == 0) {
        const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const bool needUninit = SUCCEEDED(comHr);
        IShellLinkW* shellLink = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW, reinterpret_cast<void**>(&shellLink)))
            && shellLink) {
            IPersistFile* persistFile = nullptr;
            if (SUCCEEDED(shellLink->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&persistFile)))
                && persistFile) {
                const std::wstring wLnk = targetPath.toStdWString();
                if (SUCCEEDED(persistFile->Load(wLnk.c_str(), STGM_READ))) {
                    wchar_t resolved[MAX_PATH * 2] = {};
                    if (SUCCEEDED(shellLink->GetPath(resolved, static_cast<int>(std::size(resolved)), nullptr, 0))
                        && resolved[0] != L'\0') {
                        const QString resolvedPath = QString::fromWCharArray(resolved);
                        if (QFileInfo::exists(resolvedPath)) {
                            targetPath = QDir::toNativeSeparators(resolvedPath);
                        }
                    }
                }
                persistFile->Release();
            }
            shellLink->Release();
        }
        if (needUninit) {
            CoUninitialize();
        }
    }
#endif

    QFileInfo targetFi(targetPath);
    const QString ext = targetFi.suffix().toLower();
    const bool isAllowedFile = targetFi.isDir()
        || ext == QLatin1String("exe")
        || ext == QLatin1String("lnk")
        || ext == QLatin1String("bat")
        || ext == QLatin1String("cmd")
        || ext == QLatin1String("com")
        || ext == QLatin1String("msc")
        || ext == QLatin1String("appref-ms");
    if (!isAllowedFile) {
        return {};
    }

    if (ext == QLatin1String("exe")) {
        processMatch = targetFi.completeBaseName().toLower();
    }
    if (displayName.isEmpty()) {
        displayName = targetFi.fileName();
    }

    PinnedAppItem item;
    item.id = QStringLiteral("pin-%1").arg(
        processMatch.isEmpty() ? QString::number(qHash(targetPath.toLower())) : processMatch);
    item.name = displayName;
    item.icon = targetFi.isDir() ? QStringLiteral("folder") : targetPath;
    item.target = targetPath;
    item.processMatch = processMatch;
    m_settings->pinApp(item);
    return displayName;
}

bool DockController::isPinnableDrop(const QStringList& rawUrls) const
{
    if (rawUrls.isEmpty()) {
        return false;
    }
    for (const QString& raw : rawUrls) {
        QString path = raw.trimmed();
        if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
            path = QUrl(path).toLocalFile();
        }
        const QFileInfo fi(path);
        if (!fi.exists()) {
            return false;
        }
        const QString ext = fi.suffix().toLower();
        const bool ok = fi.isDir()
            || ext == QLatin1String("exe")
            || ext == QLatin1String("lnk")
            || ext == QLatin1String("bat")
            || ext == QLatin1String("cmd")
            || ext == QLatin1String("com")
            || ext == QLatin1String("msc")
            || ext == QLatin1String("appref-ms");
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool DockController::openFilesWithApp(const QString& target, const QString& exePath,
                                      const QString& processName, const QStringList& rawUrls)
{
    if (!m_windowManager || rawUrls.isEmpty()) {
        return false;
    }

    QStringList localFiles;
    for (const QString& raw : rawUrls) {
        QString path = raw.trimmed();
        if (path.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
            path = QUrl(path).toLocalFile();
        }
        const QFileInfo fi(path);
        if (fi.exists()) {
            localFiles.push_back(QDir::toNativeSeparators(fi.absoluteFilePath()));
        }
    }
    if (localFiles.isEmpty()) {
        return false;
    }

    // 确定目标可执行程序：优先真实 exePath，其次固定应用的 target
    QString app = exePath.trimmed();
    if (app.isEmpty()) {
        app = target.trimmed();
    }
    if (app.isEmpty() || app.startsWith(QLatin1String("__")) || app.endsWith(QLatin1Char(':'))) {
        return false;
    }
    if (QFileInfo(app).isDir()) {
        return false;
    }

    const QString proc = !processName.trimmed().isEmpty()
        ? processName.trimmed().toLower()
        : QFileInfo(app).completeBaseName().toLower();

    // 1. 访达 / 资源管理器：在资源管理器中定位文件
    if (proc == QLatin1String("explorer")) {
        bool anyOk = false;
        for (const QString& f : localFiles) {
            if (m_windowManager->revealInExplorer(f)) {
                anyOk = true;
            }
        }
        return anyOk;
    }

    // 2. Windows 终端：在第一个文件所在目录打开终端
    if (proc == QLatin1String("wt") || proc == QLatin1String("windowsterminal")) {
        const QFileInfo firstFi(localFiles.first());
        const QString dir = firstFi.isDir()
            ? QDir::toNativeSeparators(firstFi.absoluteFilePath())
            : QDir::toNativeSeparators(firstFi.absolutePath());
        return m_windowManager->launchWithArgs(QStringLiteral("wt"), QStringLiteral("-d \"%1\"").arg(dir));
    }

    // 3. 记事本一次仅接受单个文件路径，多文件时逐个打开
    if (proc == QLatin1String("notepad")) {
        bool anyOk = false;
        for (const QString& f : localFiles) {
            if (m_windowManager->launchWithArgs(app, QStringLiteral("\"%1\"").arg(f))) {
                anyOk = true;
            }
        }
        QTimer::singleShot(600, this, &DockController::refreshNow);
        return anyOk;
    }

    // 4. 通用桌面应用（浏览器、编辑器、修图、播放器等）：将所有文件路径用双引号拼作命令行参数传入
    QStringList quoted;
    quoted.reserve(localFiles.size());
    for (const QString& f : localFiles) {
        quoted.push_back(QStringLiteral("\"%1\"").arg(f));
    }
    const bool ok = m_windowManager->launchWithArgs(app, quoted.join(QLatin1Char(' ')));
    if (ok) {
        QTimer::singleShot(600, this, &DockController::refreshNow);
    }
    return ok;
}

void DockController::unpinApp(const QString& id)
{
    m_settings->unpinAppById(id);
}

void DockController::reorderPinnedApp(int fromIndex, int toIndex)
{
    m_settings->reorderPinnedApp(fromIndex, toIndex);
}

void DockController::resetDefaultPinnedApps()
{
    m_settings->resetDefaultPinnedApps();
}

void DockController::openDownloads()
{
    m_windowManager->openDownloadsFolder();
}

QVariantList DockController::listDownloadsStack(int maxItems) const
{
    QVariantList result;
    const QString dlDirPath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir dir(dlDirPath);
    if (!dir.exists()) {
        return result;
    }
    const QFileInfoList entries = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Time);
    const int limit = std::min(static_cast<int>(entries.size()), std::max(1, maxItems));
    for (int i = 0; i < limit; ++i) {
        const QFileInfo& fi = entries[i];
        QVariantMap m;
        m.insert(QStringLiteral("name"), fi.fileName());
        m.insert(QStringLiteral("path"), fi.absoluteFilePath());
        m.insert(QStringLiteral("isDir"), fi.isDir());
        const QByteArray encodedPath = fi.absoluteFilePath().toUtf8().toBase64(
            QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        m.insert(QStringLiteral("iconUrl"),
                 fi.isDir()
                     ? makeBuiltinIconUrl(QStringLiteral("folder"))
                     : QStringLiteral("image://appicon/file/%1").arg(QString::fromLatin1(encodedPath)));
        result.push_back(std::move(m));
    }
    return result;
}

void DockController::openPath(const QString& path)
{
    m_windowManager->openPath(path);
}

void DockController::revealInExplorer(const QString& path)
{
    m_windowManager->revealInExplorer(path);
}

QVariantList DockController::windowsForProcess(const QString& processName) const
{
    return m_windowsByProcess.value(processName.toLower());
}

void DockController::openRecycleBin()
{
    m_windowManager->openRecycleBin();
}

void DockController::emptyRecycleBin()
{
    m_windowManager->emptyRecycleBin();
    QTimer::singleShot(400, this, &DockController::refreshNow);
}

void DockController::toggleTheme()
{
    const bool isDark = (m_settings->themeMode() != QLatin1String("light"));
    m_settings->setThemeMode(isDark ? QStringLiteral("light") : QStringLiteral("dark"));
}

void DockController::toggleGlassStyle()
{
    const bool isClassic = (m_settings->glassStyle() == QLatin1String("classic"));
    m_settings->setGlassStyle(isClassic ? QStringLiteral("tahoe") : QStringLiteral("classic"));
}

void DockController::toggleHideTaskbar()
{
    m_settings->setHideWindowsTaskbar(!m_settings->hideWindowsTaskbar());
}

void DockController::toggleAutoHide()
{
    m_settings->setDockAutoHide(!m_settings->dockAutoHide());
}

} // namespace macglass
