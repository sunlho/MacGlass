#include "platform/TaskbarManager.h"
#include "core/AppConfig.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

namespace {

constexpr wchar_t kTopAppBarClass[] = L"MacGlassTopAppBarReserveClass";
bool g_guardActive = false;
UINT g_topAppBarCallbackMsg = 0;
int g_topAppBarReservePx = 0;

void positionTopAppBarWindow(HWND hwnd, int reservePx)
{
    if (!hwnd || reservePx <= 0) {
        return;
    }
    HMONITOR primary = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(primary, &mi)) {
        return;
    }
    const RECT mon = mi.rcMonitor;

    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd;
    abd.uEdge = ABE_TOP;
    abd.rc.left = mon.left;
    abd.rc.right = mon.right;
    abd.rc.top = mon.top;
    abd.rc.bottom = mon.top + reservePx;
    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.bottom = abd.rc.top + reservePx;
    SHAppBarMessage(ABM_SETPOS, &abd);
    SetWindowPos(hwnd, HWND_BOTTOM, abd.rc.left, abd.rc.top,
                 abd.rc.right - abd.rc.left, reservePx,
                 SWP_NOACTIVATE | SWP_NOZORDER);
}

LRESULT CALLBACK topAppBarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_topAppBarCallbackMsg != 0 && msg == g_topAppBarCallbackMsg) {
        if (wp == ABN_POSCHANGED) {
            positionTopAppBarWindow(hwnd, g_topAppBarReservePx);
        }
        return 0;
    }
    if (msg == WM_DISPLAYCHANGE) {
        positionTopAppBarWindow(hwnd, g_topAppBarReservePx);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ensureTopAppBarClass()
{
    static bool registered = false;
    if (registered) {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = topAppBarWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kTopAppBarClass;
    RegisterClassExW(&wc);
    registered = true;
}

bool isTrayClass(HWND hwnd)
{
    wchar_t cls[48] = {};
    if (GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) <= 0) {
        return false;
    }
    return wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0;
}

void CALLBACK taskbarWinEventProc(HWINEVENTHOOK, DWORD event, HWND hwnd,
                                  LONG idObject, LONG, DWORD, DWORD)
{
    if (!g_guardActive || event != EVENT_OBJECT_SHOW || idObject != OBJID_WINDOW || !hwnd) {
        return;
    }
    if (isTrayClass(hwnd)) {
        ShowWindowAsync(hwnd, SW_HIDE);
    }
}

// 查找资源管理器真正的 Shell_TrayWnd（跳过本进程 TrayHost 注册的假 Shell_TrayWnd）
HWND findRealExplorerTray()
{
    const DWORD selfPid = GetCurrentProcessId();
    HWND after = nullptr;
    for (int guard = 0; guard < 32; ++guard) {
        after = FindWindowExW(nullptr, after, L"Shell_TrayWnd", nullptr);
        if (!after) {
            break;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(after, &pid);
        if (pid != 0 && pid != selfPid) {
            return after;
        }
    }
    return nullptr;
}

bool queryTaskbarAutoHide()
{
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = findRealExplorerTray();
    const UINT_PTR state = SHAppBarMessage(ABM_GETSTATE, &abd);
    return (state & ABS_AUTOHIDE) != 0;
}

void setTaskbarAutoHide(bool on)
{
    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = findRealExplorerTray();
    const UINT_PTR cur = SHAppBarMessage(ABM_GETSTATE, &abd);
    abd.lParam = static_cast<LPARAM>((cur & ABS_ALWAYSONTOP) | (on ? ABS_AUTOHIDE : 0));
    SHAppBarMessage(ABM_SETSTATE, &abd);
}

void setAllTaskbarsVisible(bool visible, bool sync = false)
{
    const int cmd = visible ? SW_SHOW : SW_HIDE;
    auto apply = [cmd, visible, sync](HWND h) {
        if (!h) {
            return;
        }
        if (visible || IsWindowVisible(h)) {
            if (sync) {
                ShowWindow(h, cmd);
            } else {
                ShowWindowAsync(h, cmd);
            }
        }
    };
    apply(findRealExplorerTray());
    HWND secBar = nullptr;
    while ((secBar = FindWindowExW(nullptr, secBar, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        apply(secBar);
    }
}

QString taskbarStateFilePath()
{
    return QDir(macglass::AppConfig().userDataDir()).filePath(QStringLiteral("taskbar-state.json"));
}

// 读取上次强杀残留的原始任务栏状态；如果文件不存在返回 false
bool loadPersistedAutoHide(bool& outHadAutoHide)
{
    QFile f(taskbarStateFilePath());
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return false;
    }
    const auto obj = doc.object();
    if (!obj.contains(QStringLiteral("hadAutoHide"))) {
        return false;
    }
    outHadAutoHide = obj.value(QStringLiteral("hadAutoHide")).toBool(false);
    return true;
}

void savePersistedAutoHide(bool hadAutoHide)
{
    const QString path = taskbarStateFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QJsonObject obj;
        obj.insert(QStringLiteral("hadAutoHide"), hadAutoHide);
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    }
}

void clearPersistedAutoHide()
{
    QFile::remove(taskbarStateFilePath());
}

} // namespace
#endif

namespace macglass {

TaskbarManager::TaskbarManager(QObject* parent)
    : QObject(parent)
{
    m_guardTimer.setInterval(1000);
    connect(&m_guardTimer, &QTimer::timeout, this, [this]() {
        if (!m_hidden) {
            return;
        }
        rehookExplorer();
#ifdef _WIN32
        setAllTaskbarsVisible(false);
#endif
    });
}

TaskbarManager::~TaskbarManager()
{
    restore();
}

void TaskbarManager::rehookExplorer()
{
#ifdef _WIN32
    HWND tray = findRealExplorerTray();
    DWORD pid = 0;
    if (tray) {
        GetWindowThreadProcessId(tray, &pid);
    }
    if (pid == m_hookedPid && m_winEventHook) {
        return;
    }
    if (m_winEventHook) {
        UnhookWinEvent(static_cast<HWINEVENTHOOK>(m_winEventHook));
        m_winEventHook = nullptr;
    }
    m_hookedPid = pid;
    if (pid != 0) {
        m_winEventHook = SetWinEventHook(
            EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW,
            nullptr, taskbarWinEventProc,
            pid, 0, WINEVENT_OUTOFCONTEXT);
    }
#endif
}

void TaskbarManager::startGuard()
{
#ifdef _WIN32
    g_guardActive = true;
    rehookExplorer();
    m_guardTimer.start();
#endif
}

void TaskbarManager::stopGuard()
{
#ifdef _WIN32
    g_guardActive = false;
    m_guardTimer.stop();
    if (m_winEventHook) {
        UnhookWinEvent(static_cast<HWINEVENTHOOK>(m_winEventHook));
        m_winEventHook = nullptr;
    }
    m_hookedPid = 0;
#endif
}

void TaskbarManager::registerTopAppBar(int topReservePx)
{
#ifdef _WIN32
    if (m_topAppBarRegistered) {
        return;
    }
    ensureTopAppBarClass();
    HMONITOR primary = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(primary, &mi)) {
        return;
    }
    const RECT mon = mi.rcMonitor;

    HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED,
        kTopAppBarClass, L"", WS_POPUP,
        mon.left, mon.top, mon.right - mon.left, topReservePx,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) {
        return;
    }
    SetLayeredWindowAttributes(hwnd, 0, 0, LWA_ALPHA);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);

    if (g_topAppBarCallbackMsg == 0) {
        g_topAppBarCallbackMsg = RegisterWindowMessageW(L"MacGlassTopAppBarCallback");
    }
    g_topAppBarReservePx = topReservePx;

    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = hwnd;
    abd.uCallbackMessage = g_topAppBarCallbackMsg;
    if (SHAppBarMessage(ABM_NEW, &abd)) {
        positionTopAppBarWindow(hwnd, topReservePx);
        m_topAppBarHwnd = hwnd;
        m_topAppBarRegistered = true;
    } else {
        DestroyWindow(hwnd);
    }
#else
    Q_UNUSED(topReservePx);
#endif
}

void TaskbarManager::unregisterTopAppBar()
{
#ifdef _WIN32
    if (m_topAppBarRegistered && m_topAppBarHwnd) {
        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        abd.hWnd = static_cast<HWND>(m_topAppBarHwnd);
        SHAppBarMessage(ABM_REMOVE, &abd);
        m_topAppBarRegistered = false;
    }
    if (m_topAppBarHwnd) {
        DestroyWindow(static_cast<HWND>(m_topAppBarHwnd));
        m_topAppBarHwnd = nullptr;
    }
#endif
}

void TaskbarManager::setHidden(bool hide)
{
    if (m_hidden == hide) {
        return;
    }
#ifdef _WIN32
    if (hide) {
        // 如果存在上次强杀/崩溃残留的 taskbar-state.json，沿用里面记录的原始状态，
        // 避免把上次残留的 ABS_AUTOHIDE=true 误当成用户原本开启了自动隐藏！
        bool persistedAutoHide = false;
        if (loadPersistedAutoHide(persistedAutoHide)) {
            m_hadAutoHide = persistedAutoHide;
        } else {
            m_hadAutoHide = queryTaskbarAutoHide();
            savePersistedAutoHide(m_hadAutoHide);
        }

        // 1:1 原版 win32-bridge.cs + win32-bridge-taskbarguard.cs：
        // 先开启自动隐藏释放底部工作区，再挂 EVENT_OBJECT_SHOW 钩子压住任务栏不让弹出
        if (!m_hadAutoHide) {
            setTaskbarAutoHide(true);
        }
        startGuard();
        setAllTaskbarsVisible(false, false);

        // 始终通过官方 SHAppBarMessage(ABE_TOP) 注册顶部 24 DIP 占位条，确保桌面图标网格不被顶部菜单栏遮挡
        HDC hdc = GetDC(nullptr);
        const int dpiY = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
        if (hdc) {
            ReleaseDC(nullptr, hdc);
        }
        const int topReservePx = MulDiv(24, dpiY, 96);
        registerTopAppBar(topReservePx);
    } else {
        unregisterTopAppBar();
        stopGuard();
        if (!m_hadAutoHide) {
            setTaskbarAutoHide(false);
        }
        setAllTaskbarsVisible(true, false);
        clearPersistedAutoHide();
        m_hasSavedWorkArea = false;
    }
#endif
    m_hidden = hide;
    emit hiddenChanged();
}

void TaskbarManager::restore()
{
    if (!m_hidden) {
        return;
    }
    setHidden(false);
}

} // namespace macglass
