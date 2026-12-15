#include "platform/ForegroundMonitor.h"

#include <QFileInfo>
#include <QHash>

#ifdef _WIN32
#include <dwmapi.h>
#include <shellapi.h>
#endif

namespace macglass {

#ifdef _WIN32
ForegroundMonitor* ForegroundMonitor::s_instance = nullptr;
#endif

namespace {

QString friendlyAppName(const QString& procLower)
{
    static const QHash<QString, QString> kMap = {
        {QStringLiteral("explorer"), QStringLiteral("访达")},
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
        {QStringLiteral("notepad"), QStringLiteral("备忘录")},
        {QStringLiteral("calculatorapp"), QStringLiteral("计算器")},
        {QStringLiteral("systemsettings"), QStringLiteral("系统设置")},
        {QStringLiteral("taskmgr"), QStringLiteral("任务管理器")},
        {QStringLiteral("regedit"), QStringLiteral("注册表编辑器")},
        {QStringLiteral("mspaint"), QStringLiteral("画图")},
        {QStringLiteral("hipsmain"), QStringLiteral("火绒安全")},
    };
    return kMap.value(procLower);
}

#ifdef _WIN32

bool isShellDesktopClass(const QString& cls)
{
    return cls == QLatin1String("Progman")
        || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd")
        || cls == QLatin1String("Shell_SecondaryTrayWnd");
}

QString windowClassName(HWND hwnd)
{
    wchar_t buf[128] = {};
    const int n = GetClassNameW(hwnd, buf, static_cast<int>(std::size(buf)));
    return (n > 0) ? QString::fromWCharArray(buf, n) : QString();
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

bool getVisibleWindowRect(HWND hwnd, RECT& visRect, RECT& winRect)
{
    if (!GetWindowRect(hwnd, &winRect)) {
        return false;
    }
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &visRect, sizeof(visRect)))) {
        return true;
    }
    visRect = winRect;
    return true;
}

// 1:1 复刻 win32-bridge-gamefs.cs ClientCoversMonitor()
bool clientCoversMonitor(HWND hwnd, const RECT& monRect)
{
    RECT cr{};
    if (!GetClientRect(hwnd, &cr)) {
        return false;
    }
    POINT pt{0, 0};
    if (!ClientToScreen(hwnd, &pt)) {
        return false;
    }
    constexpr int tol = 1;
    return pt.x <= monRect.left + tol
        && pt.y <= monRect.top + tol
        && (pt.x + cr.right) >= monRect.right - tol
        && (pt.y + cr.bottom) >= monRect.bottom - tol;
}

// 1:1 复刻 win32-bridge-gamefs.cs PointerClippedTo()
bool pointerClippedTo(HWND fg)
{
    RECT clip{};
    RECT wr{};
    if (!GetClipCursor(&clip) || !GetWindowRect(fg, &wr)) {
        return false;
    }
    constexpr int pad = 16;
    if (clip.left < wr.left - pad || clip.top < wr.top - pad
        || clip.right > wr.right + pad || clip.bottom > wr.bottom + pad) {
        return false;
    }
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) {
        return false;
    }
    const bool full = (clip.left <= vx && clip.top <= vy
                       && clip.right >= vx + vw && clip.bottom >= vy + vh);
    return !full && (clip.right - clip.left) > 50 && (clip.bottom - clip.top) > 50;
}

bool isCloakedWindow(HWND hwnd)
{
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
}

#endif // _WIN32

} // namespace

ForegroundMonitor::ForegroundMonitor(QObject* parent)
    : QObject(parent)
{
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(20);
    connect(&m_debounceTimer, &QTimer::timeout, this, &ForegroundMonitor::refreshNow);

    // 500ms 轻量兜底：捕获 ClipCursor / QUNS 等不触发 WinEvent 的游戏状态切换
    m_fallbackTimer.setInterval(500);
    connect(&m_fallbackTimer, &QTimer::timeout, this, &ForegroundMonitor::refreshNow);
}

ForegroundMonitor::~ForegroundMonitor()
{
    stop();
}

void ForegroundMonitor::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
#ifdef _WIN32
    s_instance = this;
    constexpr DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    m_fgHook = SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, &ForegroundMonitor::winEventProc, 0, 0, flags);
    m_minHook = SetWinEventHook(
        EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND,
        nullptr, &ForegroundMonitor::winEventProc, 0, 0, flags);
    m_locHook = SetWinEventHook(
        EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
        nullptr, &ForegroundMonitor::winEventProc, 0, 0, flags);
    m_destroyHook = SetWinEventHook(
        EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY,
        nullptr, &ForegroundMonitor::winEventProc, 0, 0, flags);
#endif
    refreshNow();
    m_fallbackTimer.start();
}

void ForegroundMonitor::stop()
{
    if (!m_started) {
        return;
    }
    m_started = false;
    m_debounceTimer.stop();
    m_fallbackTimer.stop();
#ifdef _WIN32
    if (m_fgHook) {
        UnhookWinEvent(m_fgHook);
        m_fgHook = nullptr;
    }
    if (m_minHook) {
        UnhookWinEvent(m_minHook);
        m_minHook = nullptr;
    }
    if (m_locHook) {
        UnhookWinEvent(m_locHook);
        m_locHook = nullptr;
    }
    if (m_destroyHook) {
        UnhookWinEvent(m_destroyHook);
        m_destroyHook = nullptr;
    }
    if (s_instance == this) {
        s_instance = nullptr;
    }
#endif
}

void ForegroundMonitor::scheduleRefresh()
{
    if (!m_debounceTimer.isActive()) {
        m_debounceTimer.start();
    }
}

#ifdef _WIN32

void CALLBACK ForegroundMonitor::winEventProc(
    HWINEVENTHOOK /*hook*/,
    DWORD event,
    HWND hwnd,
    LONG idObject,
    LONG /*idChild*/,
    DWORD /*eventThread*/,
    DWORD /*eventTime*/)
{
    ForegroundMonitor* self = s_instance;
    if (!self) {
        return;
    }

    if (event == EVENT_SYSTEM_FOREGROUND
        || event == EVENT_SYSTEM_MINIMIZESTART
        || event == EVENT_SYSTEM_MINIMIZEEND) {
        self->scheduleRefresh();
        return;
    }

    if (idObject != OBJID_WINDOW || !hwnd) {
        return;
    }

    if (event == EVENT_OBJECT_LOCATIONCHANGE) {
        // 仅在当前前台窗口自身移动/缩放（如 F11、视频全屏、最大化）时触发
        if (hwnd == GetForegroundWindow()
            || reinterpret_cast<quint64>(hwnd) == self->m_foregroundHwnd) {
            self->scheduleRefresh();
        }
        return;
    }

    if (event == EVENT_OBJECT_DESTROY) {
        if (reinterpret_cast<quint64>(hwnd) == self->m_foregroundHwnd) {
            self->scheduleRefresh();
        }
    }
}

bool ForegroundMonitor::isWindowTrueFullscreen(HWND fg, bool& outGameFs)
{
    outGameFs = false;
    if (!fg || !IsWindow(fg) || !IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }

    const QString cls = windowClassName(fg);
    if (isShellDesktopClass(cls)) {
        return false;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) {
        return false;
    }

    if (isCloakedWindow(fg)) {
        return false;
    }

    // 1. 鼠标被前台游戏锁在窗口区域内（全屏、无边框、窗口化游戏都会这样）
    if (pointerClippedTo(fg)) {
        outGameFs = true;
        return true;
    }

    // 2. 标准最大化桌面窗口（WS_THICKFRAME / WS_CAPTION + IsZoomed）不是真全屏
    const LONG_PTR style = GetWindowLongPtrW(fg, GWL_STYLE);
    const bool hasThickFrame = (style & WS_THICKFRAME) != 0;
    const bool hasCaption = (style & WS_CAPTION) == WS_CAPTION;
    if (IsZoomed(fg) && (hasThickFrame || hasCaption)) {
        return false;
    }

    // 3. 无边框真全屏（F11 浏览器视频、无边框游戏、全屏播放器）
    RECT visRect{};
    RECT winRect{};
    if (!getVisibleWindowRect(fg, visRect, winRect)) {
        return false;
    }
    const RECT& cmpRect = (hasThickFrame || hasCaption) ? visRect : winRect;

    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) {
        return false;
    }

    constexpr int fsTol = 2;
    const bool exactMonitorCover =
        cmpRect.left <= mi.rcMonitor.left + fsTol
        && cmpRect.top <= mi.rcMonitor.top + fsTol
        && cmpRect.right >= mi.rcMonitor.right - fsTol
        && cmpRect.bottom >= mi.rcMonitor.bottom - fsTol;
    if (exactMonitorCover) {
        return true;
    }

    // 4. 客户区铺满整屏（无边框游戏常带不可见边框）
    if (clientCoversMonitor(fg, mi.rcMonitor)) {
        return true;
    }

    // 5. 系统通知状态：独占 D3D 全屏 (3) 或演示模式 (4)
    QUERY_USER_NOTIFICATION_STATE quns = QUNS_ACCEPTS_NOTIFICATIONS;
    if (!(hasThickFrame && hasCaption)
        && SUCCEEDED(SHQueryUserNotificationState(&quns))
        && (quns == QUNS_RUNNING_D3D_FULL_SCREEN || quns == QUNS_PRESENTATION_MODE)) {
        if (quns == QUNS_RUNNING_D3D_FULL_SCREEN) {
            outGameFs = true;
        }
        return true;
    }

    return false;
}

#endif // _WIN32

void ForegroundMonitor::refreshNow()
{
#ifdef _WIN32
    quint64 nextHwnd = m_foregroundHwnd;
    QString nextProc = m_foregroundProcess;
    QString nextAppName = m_foregroundAppName;
    bool nextMax = m_foregroundMaximized;
    bool nextTrueFs = m_trueFullscreen;
    bool nextGameFs = m_gameFullscreen;

    HWND fg = GetForegroundWindow();
    bool updatedFg = false;

    if (fg && IsWindow(fg)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid != 0 && pid != GetCurrentProcessId()) {
            updatedFg = true;
            const QString cls = windowClassName(fg);
            if (isShellDesktopClass(cls)) {
                nextHwnd = 0;
                nextProc.clear();
                nextAppName = QStringLiteral("桌面");
                nextMax = false;
                nextTrueFs = false;
                nextGameFs = false;
            } else {
                const QString exe = queryExePathForPid(pid);
                const QString base = QFileInfo(exe).completeBaseName();
                const QString friendly = friendlyAppName(base.toLower());
                nextHwnd = reinterpret_cast<quint64>(fg);
                nextProc = base;
                nextAppName = friendly.isEmpty() ? (base.isEmpty() ? QStringLiteral("桌面") : base) : friendly;

                bool gfs = false;
                bool tfs = isWindowTrueFullscreen(fg, gfs);
                bool maxd = !tfs && IsZoomed(fg);

                // 1:1 原版 win32-bridge.cs:4163-4176：前台是子对话框/浮窗时向上追溯 owner 主窗
                if (!maxd && !tfs) {
                    HWND owner = fg;
                    for (int k = 0; k < 6; ++k) {
                        HWND parent = GetWindow(owner, GW_OWNER);
                        if (!parent || parent == owner) {
                            break;
                        }
                        owner = parent;
                    }
                    if (owner && owner != fg && IsWindowVisible(owner) && !IsIconic(owner)) {
                        bool ownerGfs = false;
                        if (isWindowTrueFullscreen(owner, ownerGfs)) {
                            tfs = true;
                            gfs = ownerGfs;
                        } else if (IsZoomed(owner)) {
                            maxd = true;
                        }
                    }
                }

                nextMax = maxd;
                nextTrueFs = tfs;
                nextGameFs = gfs;
            }
        }
    }

    // 前台在 MacGlass 自身窗口（菜单栏/灵动岛/Dock）时，校验上次外部窗口是否仍存活可见
    if (!updatedFg) {
        if (m_foregroundHwnd != 0) {
            HWND prevHwnd = reinterpret_cast<HWND>(static_cast<quintptr>(m_foregroundHwnd));
            if (!IsWindow(prevHwnd) || !IsWindowVisible(prevHwnd) || IsIconic(prevHwnd)) {
                nextHwnd = 0;
                nextProc.clear();
                nextAppName = QStringLiteral("桌面");
                nextMax = false;
                nextTrueFs = false;
                nextGameFs = false;
            } else {
                bool gfs = false;
                bool tfs = isWindowTrueFullscreen(prevHwnd, gfs);
                nextTrueFs = tfs;
                nextGameFs = gfs;
                nextMax = !tfs && IsZoomed(prevHwnd);
            }
        } else {
            nextMax = false;
            nextTrueFs = false;
            nextGameFs = false;
        }
    }

    const bool fgChanged = (nextHwnd != m_foregroundHwnd
                            || nextProc != m_foregroundProcess
                            || nextAppName != m_foregroundAppName);
    const bool fsChanged = (nextMax != m_foregroundMaximized
                            || nextTrueFs != m_trueFullscreen
                            || nextGameFs != m_gameFullscreen);

    if (!fgChanged && !fsChanged) {
        return;
    }

    m_foregroundHwnd = nextHwnd;
    m_foregroundProcess = nextProc;
    m_foregroundAppName = nextAppName;
    m_foregroundMaximized = nextMax;
    m_trueFullscreen = nextTrueFs;
    m_gameFullscreen = nextGameFs;

    emit stateChanged();
    if (fgChanged) {
        emit foregroundChanged(m_foregroundHwnd, m_foregroundProcess, m_foregroundAppName);
    }
    if (fsChanged) {
        emit fullscreenChanged(m_trueFullscreen, m_gameFullscreen, m_foregroundMaximized);
    }
#endif
}

} // namespace macglass
