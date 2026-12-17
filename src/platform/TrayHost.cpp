#include "platform/TrayHost.h"

#include <algorithm>
#include <cstring>

#include <QDateTime>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUuid>
#include <QVariantMap>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace macglass {

namespace {

QString firstTipLine(const QString& tip)
{
    const QStringList lines = tip.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
    return lines.isEmpty() ? QString() : lines.first().trimmed();
}

QString traySystemKind(const TrayIconInfo& ic)
{
    if (ic.processName.compare(QLatin1String("explorer"), Qt::CaseInsensitive) != 0) {
        return {};
    }
    const QString tip = ic.tip;
    static const QRegularExpression reBattery(
        QStringLiteral("电池|电源|充电|剩余|Battery|charging|plugged"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reVolume(
        QStringLiteral("音量|扬声器|耳机|声音|静音|Speaker|Headphone|Volume|Mute|Audio"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reBluetooth(
        QStringLiteral("蓝牙|Bluetooth"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reNetwork(
        QStringLiteral("网络|Internet|Wi-?Fi|WLAN|以太网|Ethernet|无线|Network"),
        QRegularExpression::CaseInsensitiveOption);

    if (reBattery.match(tip).hasMatch()) {
        return QStringLiteral("battery");
    }
    if (reVolume.match(tip).hasMatch() || ic.uid == 100) {
        return QStringLiteral("volume");
    }
    if (reBluetooth.match(tip).hasMatch()) {
        return QStringLiteral("bluetooth");
    }
    if (reNetwork.match(tip).hasMatch() || ic.uid == 49540) {
        return QStringLiteral("network");
    }
    return {};
}

QString trayFilterKey(const TrayIconInfo& ic)
{
    const QString proc = ic.processName.trimmed().toLower();
    if (proc == QLatin1String("explorer")) {
        const QString kind = traySystemKind(ic);
        if (!kind.isEmpty()) {
            return QStringLiteral("explorer:") + kind;
        }
        if (ic.id.startsWith(QLatin1Char('g'))) {
            return QStringLiteral("explorer:") + ic.id.toLower();
        }
        return QStringLiteral("explorer:") + QString::number(ic.uid);
    }
    if (!proc.isEmpty()) {
        return proc;
    }
    return ic.id.toLower();
}

QString trayDisplayName(const TrayIconInfo& ic, const QString& filterKey)
{
    if (filterKey == QLatin1String("explorer:volume")) {
        return QStringLiteral("扬声器");
    }
    if (filterKey == QLatin1String("explorer:network")) {
        return QStringLiteral("网络");
    }
    if (filterKey == QLatin1String("explorer:battery")) {
        return QStringLiteral("电源");
    }
    if (filterKey == QLatin1String("explorer:bluetooth")) {
        return QStringLiteral("蓝牙");
    }
    if (filterKey == QLatin1String("taskmgr")) {
        return QStringLiteral("任务管理器");
    }
    if (filterKey == QLatin1String("ravcpl64")) {
        return QStringLiteral("Realtek 高清晰音频管理器");
    }
    const QString line = firstTipLine(ic.tip);
    if (!line.isEmpty()) {
        return line;
    }
    return ic.processName.isEmpty() ? filterKey : ic.processName;
}

QString traySubtitle(const TrayIconInfo& ic, const QString& displayName)
{
    const QString line = firstTipLine(ic.tip);
    if (!line.isEmpty() && line != displayName) {
        return line;
    }
    return ic.processName;
}

#ifdef _WIN32
constexpr int kTraySig = 0x34753423;
constexpr UINT kNinSelect = 0x0400;
constexpr UINT kNimAdd = 0;
constexpr UINT kNimModify = 1;
constexpr UINT kNimDelete = 2;
constexpr UINT kNimSetFocus = 3;
constexpr UINT kNimSetVersion = 4;
constexpr UINT kNifMessage = 0x1;
constexpr UINT kNifIcon = 0x2;
constexpr UINT kNifTip = 0x4;
constexpr UINT kNifState = 0x8;
constexpr UINT kNifGuid = 0x20;
constexpr UINT kNisHidden = 0x1;

TrayHost* g_trayHost = nullptr;

qint32 readI32(const BYTE* p, int off)
{
    qint32 v = 0;
    std::memcpy(&v, p + off, sizeof(v));
    return v;
}

quint32 readU32(const BYTE* p, int off)
{
    quint32 v = 0;
    std::memcpy(&v, p + off, sizeof(v));
    return v;
}

QString readUtf16Str(const BYTE* p, int off, int maxChars, int cb)
{
    const int avail = std::min(maxChars, (cb - off) / 2);
    if (avail <= 0) {
        return {};
    }
    const auto* w = reinterpret_cast<const char16_t*>(p + off);
    int len = 0;
    while (len < avail && w[len] != 0) {
        ++len;
    }
    return QString::fromUtf16(w, len);
}

QString queryExePathByPid(DWORD pid)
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

// 查找资源管理器真正的 Shell_TrayWnd（跳过本进程自己的假 Shell_TrayWnd）
HWND findExplorerShellTray(HWND selfHwnd)
{
    HWND found = nullptr;
    HWND after = nullptr;
    const DWORD selfPid = GetCurrentProcessId();
    for (int guard = 0; guard < 32; ++guard) {
        after = FindWindowExW(nullptr, after, L"Shell_TrayWnd", nullptr);
        if (!after) {
            break;
        }
        if (after == selfHwnd) {
            continue;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(after, &pid);
        if (pid == selfPid) {
            continue;
        }
        const QString proc = QFileInfo(queryExePathByPid(pid)).completeBaseName().toLower();
        if (proc == QLatin1String("explorer")) {
            return after;
        }
        if (!found) {
            found = after;
        }
    }
    return found;
}

// 立即将 HICON 转为 32-bit Top-Down ARGB QImage（应用发送后往往立刻 DestroyIcon）
QImage hiconToQImage(HICON hIcon)
{
    if (!hIcon) {
        return {};
    }
    ICONINFO ii{};
    if (!GetIconInfo(hIcon, &ii)) {
        return {};
    }
    BITMAP bm{};
    int w = 32;
    int h = 32;
    if (ii.hbmColor && GetObjectW(ii.hbmColor, sizeof(bm), &bm)) {
        w = bm.bmWidth;
        h = bm.bmHeight;
    } else if (ii.hbmMask && GetObjectW(ii.hbmMask, sizeof(bm), &bm)) {
        w = bm.bmWidth;
        h = bm.bmHeight / 2;
    }
    if (w <= 0 || h <= 0 || w > 256 || h > 256) {
        w = 32;
        h = 32;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // Top-Down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    QImage out;
    if (memDc && dib && bits) {
        std::memset(bits, 0, static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        HGDIOBJ old = SelectObject(memDc, dib);
        DrawIconEx(memDc, 0, 0, hIcon, w, h, 0, nullptr, DI_NORMAL);
        SelectObject(memDc, old);

        // 检查是否全零 alpha（老式 24bpp 图标），若是则从 mask 位图补全 alpha
        const auto* px = static_cast<const quint32*>(bits);
        bool hasAlpha = false;
        bool hasRgb = false;
        for (int i = 0; i < w * h; ++i) {
            if ((px[i] & 0xFF000000u) != 0) {
                hasAlpha = true;
                break;
            }
            if ((px[i] & 0x00FFFFFFu) != 0) {
                hasRgb = true;
            }
        }
        out = QImage(w, h, QImage::Format_ARGB32);
        std::memcpy(out.bits(), bits, static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        if (!hasAlpha && hasRgb) {
            for (int y = 0; y < h; ++y) {
                auto* row = reinterpret_cast<QRgb*>(out.scanLine(y));
                for (int x = 0; x < w; ++x) {
                    if ((row[x] & 0x00FFFFFFu) != 0) {
                        row[x] |= 0xFF000000u;
                    }
                }
            }
        }
    }
    if (dib) DeleteObject(dib);
    if (memDc) DeleteDC(memDc);
    if (screenDc) ReleaseDC(nullptr, screenDc);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return out;
}

LPARAM makeXYParam(int lo, int hi)
{
    return static_cast<LPARAM>(static_cast<DWORD>((static_cast<WORD>(lo)) | (static_cast<DWORD>(static_cast<WORD>(hi)) << 16)));
}
#endif

} // namespace

TrayHost::TrayHost(QObject* parent)
    : QObject(parent)
{
    m_flushTimer.setSingleShot(true);
    m_flushTimer.setInterval(100);
    connect(&m_flushTimer, &QTimer::timeout, this, &TrayHost::flushIcons);

    m_topmostTimer.setInterval(500);
    connect(&m_topmostTimer, &QTimer::timeout, this, &TrayHost::onTopmostTick);

    m_housekeepTimer.setInterval(3000);
    connect(&m_housekeepTimer, &QTimer::timeout, this, &TrayHost::onHousekeepTick);

    m_rebroadcastTimer.setSingleShot(true);
    connect(&m_rebroadcastTimer, &QTimer::timeout, this, &TrayHost::onRebroadcastTick);
}

TrayHost::~TrayHost()
{
    stop();
}

void TrayHost::start()
{
    if (m_running) {
        return;
    }
    m_running = true;

#ifdef _WIN32
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = reinterpret_cast<WNDPROC>(&TrayHost::wndProc);
    wc.hInstance = inst;
    wc.lpszClassName = L"Shell_TrayWnd";
    RegisterClassExW(&wc); // 若之前已注册也安全

    g_trayHost = this;
    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
        L"Shell_TrayWnd", L"", WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        g_trayHost = nullptr;
        m_running = false;
        return;
    }
    m_hwnd = hwnd;

    SetLayeredWindowAttributes(hwnd, 0, 0, LWA_ALPHA);
    m_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    if (m_msgTaskbarCreated != 0) {
        ChangeWindowMessageFilterEx(hwnd, m_msgTaskbarCreated, MSGFLT_ALLOW, nullptr);
    }

    m_lastExplorerTray = findExplorerShellTray(hwnd);
    m_housekeepTimer.start();

    if (m_interceptEnabled) {
        makeTopmost();
        m_topmostTimer.start();
        // 推迟到 Qt 事件循环 app.exec() 真正跑起来后再发首次 TaskbarCreated（300ms），
        // 避免在主线程阻塞加载 QML 时广播导致应用 Shell_NotifyIconW 同步发送 WM_COPYDATA 超时丢图标；
        // 4000ms 后再补发一次，避开 Electron/Qt 应用 1~2s 的重复广播防抖窗口
        m_startupBroadcastStep = 0;
        m_rebroadcastTimer.start(300);
    } else {
        m_startupBroadcastStep = 2;
        demoteFromTopmost();
    }
#endif
}

void TrayHost::setInterceptEnabled(bool enabled)
{
    if (m_interceptEnabled == enabled) {
        return;
    }
    m_interceptEnabled = enabled;
    if (!m_running) {
        return;
    }
#ifdef _WIN32
    if (enabled) {
        makeTopmost();
        m_topmostTimer.start();
        m_startupBroadcastStep = 1;
        m_rebroadcastTimer.start(400);
    } else {
        m_topmostTimer.stop();
        m_rebroadcastTimer.stop();
        m_startupBroadcastStep = 2;
        demoteFromTopmost();
    }
#endif
}

void TrayHost::stop()
{
    if (!m_running) {
        return;
    }
    m_running = false;
    m_flushTimer.stop();
    m_topmostTimer.stop();
    m_housekeepTimer.stop();
    m_rebroadcastTimer.stop();

#ifdef _WIN32
    if (g_trayHost == this) {
        g_trayHost = nullptr;
    }
    if (m_hwnd) {
        DestroyWindow(static_cast<HWND>(m_hwnd));
        m_hwnd = nullptr;
    }
#endif
}

void TrayHost::makeTopmost()
{
#ifdef _WIN32
    if (m_hwnd) {
        SetWindowPos(static_cast<HWND>(m_hwnd), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#endif
}

void TrayHost::demoteFromTopmost()
{
#ifdef _WIN32
    if (m_hwnd) {
        HWND h = static_cast<HWND>(m_hwnd);
        // 先取消置顶再沉到底层，确保 FindWindowW(L"Shell_TrayWnd", nullptr) 永远优先命中真 Explorer 任务栏
        SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(h, HWND_BOTTOM, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#endif
}

void TrayHost::broadcastTaskbarCreated()
{
#ifdef _WIN32
    if (!m_msgTaskbarCreated || !m_hwnd) {
        return;
    }
    // 广播前确保假 Shell_TrayWnd 处于 Z-Order 顶部，保证 FindWindowW(L"Shell_TrayWnd", nullptr) 命中我们而非真任务栏
    if (m_interceptEnabled) {
        makeTopmost();
        if (FindWindowW(L"Shell_TrayWnd", nullptr) != static_cast<HWND>(m_hwnd)) {
            makeTopmost();
        }
    }
    m_lastBroadcastMs = QDateTime::currentMSecsSinceEpoch();
    PostMessageW(HWND_BROADCAST, m_msgTaskbarCreated, 0, 0);

    // 关键（1:1 原版 win32-bridge-tray.cs）：
    // HWND_BROADCAST 不投递给 HWND_MESSAGE 窗口；微信 4.x (Qt) / Electron / Tauri (Clash Verge) 常挂在 HWND_MESSAGE 上，必须逐个补发
    const DWORD selfPid = GetCurrentProcessId();
    HWND cur = nullptr;
    for (int guard = 0; guard < 8192; ++guard) {
        cur = FindWindowExW(HWND_MESSAGE, cur, nullptr, nullptr);
        if (!cur) {
            break;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(cur, &pid);
        if (pid == 0 || pid == selfPid) {
            continue;
        }
        PostMessageW(cur, m_msgTaskbarCreated, 0, 0);
    }
#endif
}

void TrayHost::scheduleFlush()
{
    if (m_flushPending) {
        return;
    }
    m_flushPending = true;
    m_flushTimer.start();
}

void TrayHost::onTopmostTick()
{
#ifdef _WIN32
    if (!m_hwnd || !m_interceptEnabled) {
        return;
    }
    if (FindWindowW(L"Shell_TrayWnd", nullptr) != static_cast<HWND>(m_hwnd)) {
        makeTopmost();
        if (QDateTime::currentMSecsSinceEpoch() - m_lastBroadcastMs > 20000) {
            m_rebroadcastTimer.start(800);
        }
    }
#endif
}

void TrayHost::onRebroadcastTick()
{
    if (!m_running || !m_interceptEnabled) {
        return;
    }
    makeTopmost();
    broadcastTaskbarCreated();
    if (m_startupBroadcastStep == 0) {
        m_startupBroadcastStep = 1;
        m_rebroadcastTimer.start(4000);
    } else {
        m_startupBroadcastStep = 2;
    }
}

void TrayHost::onHousekeepTick()
{
#ifdef _WIN32
    if (!m_hwnd) {
        return;
    }
    QStringList dead;
    for (auto it = m_icons.constBegin(); it != m_icons.constEnd(); ++it) {
        HWND w = reinterpret_cast<HWND>(static_cast<uintptr_t>(it.value().hwnd));
        if (!w || !IsWindow(w)) {
            dead.push_back(it.key());
        }
    }
    if (!dead.isEmpty()) {
        QMutexLocker lock(&m_imgMutex);
        for (const auto& k : dead) {
            m_icons.remove(k);
            m_iconImages.remove(k);
            m_modifyNudged.remove(k);
        }
        lock.unlock();
        scheduleFlush();
    }

    HWND ex = findExplorerShellTray(static_cast<HWND>(m_hwnd));
    if (ex && ex != static_cast<HWND>(m_lastExplorerTray)) {
        const bool hadOld = (m_lastExplorerTray != nullptr);
        m_lastExplorerTray = ex;
        if (hadOld && m_interceptEnabled) {
            makeTopmost();
            m_rebroadcastTimer.start(1500);
        }
    }
#endif
}

bool TrayHost::handleTrayData(const void* data, int cb)
{
#ifdef _WIN32
    const int B = 8; // SHELLTRAYDATA: int32 sig + int32 dwMessage + NOTIFYICONDATA (32-bit handles)
    if (!data || cb < B + 24) {
        return false;
    }
    const auto* p = static_cast<const BYTE*>(data);
    if (readI32(p, 0) != kTraySig) {
        return false;
    }

    const quint32 nim = readU32(p, 4);
    const quint32 wnd = readU32(p, B + 4);
    const quint32 uid = readU32(p, B + 8);
    const quint32 flags = readU32(p, B + 12);
    const quint32 callback = readU32(p, B + 16);
    const quint32 hIcon32 = readU32(p, B + 20);

    QString id;
    if ((flags & kNifGuid) != 0 && cb >= B + 952) {
        QByteArray rawGuid(reinterpret_cast<const char*>(p + B + 936), 16);
        const QUuid u = QUuid::fromRfc4122(rawGuid);
        if (!u.isNull()) {
            id = QStringLiteral("g") + u.toString(QUuid::Id128);
        }
    }
    if (id.isEmpty()) {
        id = QStringLiteral("w%1_%2").arg(wnd).arg(uid);
    }

    auto it = m_icons.find(id);
    if (nim == kNimDelete) {
        if (it == m_icons.end()) {
            return false;
        }
        m_icons.erase(it);
        m_modifyNudged.remove(id);
        {
            QMutexLocker lock(&m_imgMutex);
            m_iconImages.remove(id);
        }
        scheduleFlush();
        return true;
    }
    if (nim == kNimSetFocus) {
        return it != m_icons.end();
    }
    if (nim == kNimSetVersion) {
        if (it == m_icons.end()) {
            return false;
        }
        it->version = (cb >= B + 804) ? readI32(p, B + 800) : 0;
        return true;
    }
    if (nim != kNimAdd && nim != kNimModify) {
        return false;
    }

    HWND targetHwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(wnd));
    if (it == m_icons.end()) {
        if (nim == kNimModify && (!targetHwnd || !IsWindow(targetHwnd))) {
            return false;
        }
        TrayIconInfo info;
        info.id = id;
        info.seq = ++m_seqCounter;
        it = m_icons.insert(id, info);
        if (nim == kNimModify && targetHwnd && m_msgTaskbarCreated != 0 && !m_modifyNudged.contains(id)) {
            m_modifyNudged.insert(id);
            PostMessageW(targetHwnd, m_msgTaskbarCreated, 0, 0);
        }
    }

    if (nim == kNimAdd) {
        it->hidden = false;
    }
    if (wnd != 0) {
        it->hwnd = wnd;
    }
    it->uid = uid;

    DWORD pid = 0;
    if (it->hwnd != 0) {
        GetWindowThreadProcessId(reinterpret_cast<HWND>(static_cast<uintptr_t>(it->hwnd)), &pid);
    }
    it->pid = pid;
    if (pid != 0 && it->exePath.isEmpty()) {
        it->exePath = queryExePathByPid(pid);
        it->processName = QFileInfo(it->exePath).completeBaseName().toLower();
    }

    if ((flags & kNifMessage) != 0) {
        it->callbackMsg = callback;
    }
    if ((flags & kNifTip) != 0) {
        it->tip = readUtf16Str(p, B + 24, 128, cb);
    }
    if ((flags & kNifState) != 0 && cb >= B + 288) {
        const quint32 st = readU32(p, B + 280);
        const quint32 mask = readU32(p, B + 284);
        if ((mask & kNisHidden) != 0) {
            it->hidden = (st & kNisHidden) != 0;
        }
    }
    if ((flags & kNifIcon) != 0 && hIcon32 != 0) {
        HICON hIcon = reinterpret_cast<HICON>(static_cast<uintptr_t>(hIcon32));
        QImage img = hiconToQImage(hIcon);
        if (!img.isNull()) {
            QMutexLocker lock(&m_imgMutex);
            m_iconImages.insert(id, std::move(img));
            it->iconRev += 1;
        }
    }

    scheduleFlush();
    return true;
#else
    Q_UNUSED(data);
    Q_UNUSED(cb);
    return false;
#endif
}

bool TrayHost::handleIconRect(const void* data, int cb, qintptr& outResult)
{
#ifdef _WIN32
    outResult = 0;
    const int hOff = 16;
    const int uOff = (cb >= 44) ? 24 : 20;
    const int gOff = uOff + 4;
    if (!data || cb < uOff + 4) {
        return false;
    }
    const auto* p = static_cast<const BYTE*>(data);
    if (readI32(p, 0) != kTraySig) {
        return false;
    }
    const int which = readI32(p, 4);
    const quint32 wnd = readU32(p, hOff);
    const quint32 uid = readU32(p, uOff);

    QString id;
    if (cb >= gOff + 16) {
        QByteArray rawGuid(reinterpret_cast<const char*>(p + gOff), 16);
        const QUuid u = QUuid::fromRfc4122(rawGuid);
        if (!u.isNull()) {
            id = QStringLiteral("g") + u.toString(QUuid::Id128);
        }
    }
    if (id.isEmpty()) {
        id = QStringLiteral("w%1_%2").arg(wnd).arg(uid);
    }

    QRect rc;
    auto it = m_icons.constFind(id);
    if (it != m_icons.constEnd() && it->screenRectPx.isValid()) {
        rc = it->screenRectPx;
    } else {
        for (auto jt = m_icons.constBegin(); jt != m_icons.constEnd(); ++jt) {
            if (jt->hwnd == wnd && jt->screenRectPx.isValid()) {
                rc = jt->screenRectPx;
                break;
            }
        }
    }
    if (!rc.isValid()) {
        return false;
    }
    if (which == 1) {
        outResult = makeXYParam(rc.left(), rc.top());
        return true;
    }
    if (which == 2) {
        outResult = makeXYParam(rc.right(), rc.bottom());
        return true;
    }
    return false;
#else
    Q_UNUSED(data);
    Q_UNUSED(cb);
    Q_UNUSED(outResult);
    return false;
#endif
}

void TrayHost::setHiddenTrayKeys(const QStringList& keys)
{
    QSet<QString> next;
    next.reserve(keys.size());
    for (const QString& k : keys) {
        const QString norm = k.trimmed().toLower();
        if (!norm.isEmpty()) {
            next.insert(norm);
        }
    }
    if (next == m_hiddenTrayKeys) {
        return;
    }
    m_hiddenTrayKeys = std::move(next);
    flushIcons();
}

void TrayHost::flushIcons()
{
    m_flushPending = false;

#ifdef _WIN32
    const DWORD selfPid = GetCurrentProcessId();
#else
    const quint32 selfPid = 0;
#endif

    QVector<TrayIconInfo> list;
    list.reserve(m_icons.size());
    for (auto it = m_icons.constBegin(); it != m_icons.constEnd(); ++it) {
        const auto& ic = it.value();
        if (ic.hidden || ic.pid == selfPid) {
            continue;
        }
        list.push_back(ic);
    }
    std::sort(list.begin(), list.end(), [](const TrayIconInfo& a, const TrayIconInfo& b) {
        return a.seq < b.seq;
    });

    QVariantList next;
    QVariantList nextAll;
    QSet<QString> seenFilterKeys;
    next.reserve(list.size());
    nextAll.reserve(list.size());
    for (const auto& ic : list) {
        const QString filterKey = trayFilterKey(ic);
        const bool filtered = m_hiddenTrayKeys.contains(filterKey);
        const QString displayName = trayDisplayName(ic, filterKey);
        const QString subtitle = traySubtitle(ic, displayName);

        QVariantMap m;
        m.insert(QStringLiteral("id"), ic.id);
        m.insert(QStringLiteral("filterKey"), filterKey);
        m.insert(QStringLiteral("tip"), ic.tip.isEmpty() ? ic.processName : ic.tip);
        m.insert(QStringLiteral("displayName"), displayName);
        m.insert(QStringLiteral("subtitle"), subtitle);
        m.insert(QStringLiteral("processName"), ic.processName);
        m.insert(QStringLiteral("exePath"), ic.exePath);
        m.insert(QStringLiteral("filtered"), filtered);

        bool hasTrayImg = false;
        {
            QMutexLocker lock(&m_imgMutex);
            hasTrayImg = m_iconImages.contains(ic.id);
        }
        if (hasTrayImg) {
            m.insert(QStringLiteral("iconUrl"),
                     QStringLiteral("image://trayicon/%1?v=%2").arg(ic.id).arg(ic.iconRev));
        } else if (!ic.exePath.isEmpty()) {
            const QByteArray b64 = ic.exePath.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
            m.insert(QStringLiteral("iconUrl"), QStringLiteral("image://appicon/exe/") + QString::fromLatin1(b64));
        } else {
            m.insert(QStringLiteral("iconUrl"), QString());
        }

        if (!seenFilterKeys.contains(filterKey)) {
            seenFilterKeys.insert(filterKey);
            nextAll.push_back(m);
        }
        if (!filtered) {
            next.push_back(std::move(m));
        }
    }

    m_qmlIcons = std::move(next);
    m_allQmlIcons = std::move(nextAll);
    emit iconsChanged();
}

void TrayHost::sendTrayMouse(const TrayIconInfo& ic, unsigned int mouseMsg, int x, int y, bool usePost)
{
#ifdef _WIN32
    HWND target = reinterpret_cast<HWND>(static_cast<uintptr_t>(ic.hwnd));
    if (!target || !IsWindow(target) || ic.callbackMsg == 0) {
        return;
    }
    WPARAM wp = 0;
    LPARAM lp = 0;
    if (ic.version >= 4) {
        wp = static_cast<WPARAM>(makeXYParam(x, y));
        lp = makeXYParam(static_cast<int>(mouseMsg), static_cast<int>(ic.uid));
    } else {
        wp = static_cast<WPARAM>(ic.uid);
        lp = static_cast<LPARAM>(mouseMsg);
    }
    if (usePost) {
        PostMessageW(target, ic.callbackMsg, wp, lp);
    } else {
        SendNotifyMessageW(target, ic.callbackMsg, wp, lp);
    }
#else
    Q_UNUSED(ic);
    Q_UNUSED(mouseMsg);
    Q_UNUSED(x);
    Q_UNUSED(y);
    Q_UNUSED(usePost);
#endif
}

void TrayHost::clickIcon(const QString& id, const QString& button, int physX, int physY, bool wake)
{
#ifdef _WIN32
    auto it = m_icons.constFind(id);
    if (it == m_icons.constEnd()) {
        return;
    }
    const TrayIconInfo ic = it.value();
    if (ic.callbackMsg == 0) {
        return;
    }

    AllowSetForegroundWindow(ASFW_ANY);
    if (ic.pid != 0) {
        AllowSetForegroundWindow(ic.pid);
    }

    if (wake) {
        sendTrayMouse(ic, WM_MOUSEMOVE, physX, physY, true);
        if (button == QLatin1String("double")) {
            sendTrayMouse(ic, WM_LBUTTONDOWN, physX, physY, true);
            sendTrayMouse(ic, WM_LBUTTONUP, physX, physY, true);
            Sleep(40);
            sendTrayMouse(ic, WM_LBUTTONDBLCLK, physX, physY, true);
            sendTrayMouse(ic, WM_LBUTTONUP, physX, physY, true);
        } else {
            sendTrayMouse(ic, WM_LBUTTONDOWN, physX, physY, true);
            sendTrayMouse(ic, WM_LBUTTONUP, physX, physY, true);
            if (ic.version >= 3) {
                sendTrayMouse(ic, kNinSelect, physX, physY, true);
            }
        }
        return;
    }

    if (button == QLatin1String("right")) {
        sendTrayMouse(ic, WM_RBUTTONDOWN, physX, physY, false);
        sendTrayMouse(ic, WM_RBUTTONUP, physX, physY, false);
        if (ic.version >= 3) {
            sendTrayMouse(ic, WM_CONTEXTMENU, physX, physY, false);
        }
    } else if (button == QLatin1String("double")) {
        sendTrayMouse(ic, WM_MOUSEMOVE, physX, physY, true);
        sendTrayMouse(ic, WM_LBUTTONDBLCLK, physX, physY, true);
        sendTrayMouse(ic, WM_LBUTTONUP, physX, physY, true);
    } else {
        sendTrayMouse(ic, WM_LBUTTONDOWN, physX, physY, false);
        sendTrayMouse(ic, WM_LBUTTONUP, physX, physY, false);
        if (ic.version >= 3) {
            sendTrayMouse(ic, kNinSelect, physX, physY, false);
        }
    }
#else
    Q_UNUSED(id);
    Q_UNUSED(button);
    Q_UNUSED(physX);
    Q_UNUSED(physY);
    Q_UNUSED(wake);
#endif
}

bool TrayHost::wakeByProcess(const QString& processName)
{
    const QString target = processName.trimmed().toLower();
    if (target.isEmpty()) {
        return false;
    }
    const bool isWeChat = (target == QLatin1String("weixin") || target == QLatin1String("wechat"));
    for (auto it = m_icons.constBegin(); it != m_icons.constEnd(); ++it) {
        const auto& ic = it.value();
        if (ic.callbackMsg == 0) {
            continue;
        }
        const bool match = (ic.processName == target)
            || (isWeChat && (ic.processName == QLatin1String("weixin") || ic.processName == QLatin1String("wechat")
                             || ic.tip.contains(QStringLiteral("微信"))));
        if (match) {
            const int x = ic.screenRectPx.isValid() ? ic.screenRectPx.center().x() : 1200;
            const int y = ic.screenRectPx.isValid() ? ic.screenRectPx.bottom() : 28;
            clickIcon(ic.id, QStringLiteral("left"), x, y, true);
            return true;
        }
    }
    return false;
}

bool TrayHost::hasProcess(const QString& processName) const
{
    const QString target = processName.trimmed().toLower();
    if (target.isEmpty()) {
        return false;
    }
    const bool isWeChat = (target == QLatin1String("weixin") || target == QLatin1String("wechat"));
    for (auto it = m_icons.constBegin(); it != m_icons.constEnd(); ++it) {
        const auto& ic = it.value();
        if (ic.callbackMsg == 0) {
            continue;
        }
        if (ic.processName == target
            || (isWeChat && (ic.processName == QLatin1String("weixin") || ic.processName == QLatin1String("wechat")
                             || ic.tip.contains(QStringLiteral("微信"))))) {
            return true;
        }
    }
    return false;
}

void TrayHost::updateIconRect(const QString& id, int leftPx, int topPx, int rightPx, int bottomPx)
{
    auto it = m_icons.find(id);
    if (it != m_icons.end()) {
        it->screenRectPx = QRect(QPoint(leftPx, topPx), QPoint(rightPx, bottomPx));
    }
}

QImage TrayHost::imageForId(const QString& id) const
{
    const QString cleanId = id.section(QLatin1Char('?'), 0, 0);
    QMutexLocker lock(&m_imgMutex);
    return m_iconImages.value(cleanId);
}

#ifdef _WIN32
qintptr __stdcall TrayHost::wndProc(void* hwndPtr, unsigned int msg, quintptr wp, qintptr lp)
{
    HWND h = static_cast<HWND>(hwndPtr);
    if (g_trayHost && h == static_cast<HWND>(g_trayHost->m_hwnd)) {
        if (msg == WM_COPYDATA && lp != 0) {
            const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lp);
            const auto kind = static_cast<qintptr>(cds->dwData);
            bool ours = false;
            qintptr ourRes = 0;
            if (kind == 1) {
                ours = g_trayHost->handleTrayData(cds->lpData, static_cast<int>(cds->cbData));
            } else if (kind == 3) {
                ours = g_trayHost->handleIconRect(cds->lpData, static_cast<int>(cds->cbData), ourRes);
            }

            // 原样转发给资源管理器真任务栏，保证系统任务栏和 AppBar 完全正常工作
            // 关键防死锁：若发送方就是 Explorer 进程自身（如 Win11 托盘溢出窗口交互），绝不反向同步 SendMessage 回去
            DWORD_PTR exRes = 0;
            bool forwarded = false;
            HWND ex = findExplorerShellTray(h);
            if (ex) {
                DWORD exPid = 0;
                const DWORD exTid = GetWindowThreadProcessId(ex, &exPid);
                HWND sender = reinterpret_cast<HWND>(wp);
                DWORD senderPid = 0;
                const DWORD senderTid = sender ? GetWindowThreadProcessId(sender, &senderPid) : 0;
                const bool fromExplorer = (senderTid != 0 && senderTid == exTid)
                    || (senderPid != 0 && senderPid == exPid);
                if (!fromExplorer) {
                    const UINT timeoutMs = (kind == 1 || kind == 3) ? 250u : 1500u;
                    if (SendMessageTimeoutW(ex, WM_COPYDATA, wp, lp, SMTO_ABORTIFHUNG, timeoutMs, &exRes) != 0) {
                        forwarded = true;
                    }
                }
            }
            // 关键：Explorer 收到转发的 WM_COPYDATA（尤其是 NIM_DELETE / TaskbarCreated）后会立即把真 Shell_TrayWnd
            // 提回 Z-Order 顶层；若不在此刻立即抢回置顶，应用紧接着发出的 NIM_ADD 会全部被真 Explorer 截胡导致图标丢失
            if (g_trayHost->m_interceptEnabled && FindWindowW(L"Shell_TrayWnd", nullptr) != h) {
                g_trayHost->makeTopmost();
            }
            if (kind == 1) {
                return (ours || (forwarded && exRes != 0)) ? 1 : 0;
            }
            if (kind == 3 && ours) {
                return ourRes;
            }
            return static_cast<qintptr>(exRes);
        }
        if (msg == WM_WINDOWPOSCHANGING && lp != 0) {
            auto* wpos = reinterpret_cast<WINDOWPOS*>(lp);
            if ((wpos->flags & SWP_SHOWWINDOW) != 0) {
                wpos->flags &= ~SWP_SHOWWINDOW;
            }
            return 0;
        }
        if (msg == WM_COMMAND) {
            HWND ex = findExplorerShellTray(h);
            if (ex) {
                PostMessageW(ex, msg, wp, lp);
            }
            return 0;
        }
        if (g_trayHost->m_msgTaskbarCreated != 0 && msg == g_trayHost->m_msgTaskbarCreated) {
            if (g_trayHost->m_interceptEnabled
                && QDateTime::currentMSecsSinceEpoch() - g_trayHost->m_lastBroadcastMs > 5000) {
                g_trayHost->makeTopmost();
                g_trayHost->m_rebroadcastTimer.start(1500);
            }
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
#endif

TrayIconProvider::TrayIconProvider(TrayHost* host)
    : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
    , m_host(host)
{
}

QImage TrayIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    Q_UNUSED(requestedSize);
    QImage img = m_host ? m_host->imageForId(id) : QImage();
    if (size) {
        *size = img.size();
    }
    return img;
}

} // namespace macglass
