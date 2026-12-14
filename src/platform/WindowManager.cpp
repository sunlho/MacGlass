#include "platform/WindowManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>

namespace {

bool isWindowCloaked(HWND hwnd)
{
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)))) {
        return cloaked != 0;
    }
    return false;
}

QString queryProcessPath(DWORD pid)
{
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = static_cast<DWORD>(std::size(buf));
    QString result;
    if (QueryFullProcessImageNameW(hProc, 0, buf, &len) && len > 0) {
        result = QString::fromWCharArray(buf, static_cast<int>(len));
    }
    CloseHandle(hProc);
    return result;
}

bool isAltTabCandidate(HWND hwnd, DWORD selfPid)
{
    if (!IsWindowVisible(hwnd)) {
        return false;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == selfPid) {
        return false;
    }

    // 过滤被挂起/隐藏在别的虚拟桌面的 UWP 窗口
    if (isWindowCloaked(hwnd)) {
        return false;
    }

    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) {
        return false;
    }
    if (exStyle & WS_EX_NOACTIVATE) {
        return false;
    }

    // 有 owner 且没显式声明 APPWINDOW 的通常是附属弹窗/悬浮条
    if (GetWindow(hwnd, GW_OWNER) != nullptr && !(exStyle & WS_EX_APPWINDOW)) {
        return false;
    }

    // 标题为空的窗口跳过
    if (GetWindowTextLengthW(hwnd) <= 0) {
        return false;
    }

    // 过滤系统桌面外壳窗口
    wchar_t className[128] = {};
    GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
    const QString cls = QString::fromWCharArray(className);
    if (cls == QLatin1String("Progman") || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd") || cls == QLatin1String("Shell_SecondaryTrayWnd")
        || cls == QLatin1String("Windows.UI.Core.CoreWindow")) {
        return false;
    }

    // 非最小化窗口检查矩形大小（过滤 0x0 幽灵窗）
    if (!IsIconic(hwnd)) {
        RECT rc{};
        if (!GetWindowRect(hwnd, &rc) || (rc.right - rc.left) < 40 || (rc.bottom - rc.top) < 30) {
            return false;
        }
    }

    return true;
}

struct EnumContext {
    QVector<macglass::NativeWindowInfo>* list = nullptr;
    DWORD selfPid = 0;
    HWND foreground = nullptr;
};

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam)
{
    auto* ctx = reinterpret_cast<EnumContext*>(lParam);
    if (!isAltTabCandidate(hwnd, ctx->selfPid)) {
        return TRUE;
    }

    const int titleLen = GetWindowTextLengthW(hwnd);
    QString title;
    if (titleLen > 0) {
        std::wstring buf(static_cast<size_t>(titleLen + 1), L'\0');
        const int copied = GetWindowTextW(hwnd, buf.data(), titleLen + 1);
        title = QString::fromWCharArray(buf.data(), copied).trimmed();
    }
    if (title.isEmpty()) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    QString exePath = queryProcessPath(pid);
    QString procName = QFileInfo(exePath).completeBaseName().toLower();

    // UWP 应用宿主是 ApplicationFrameHost.exe，尝试取内部 CoreWindow 对应的真实子进程名
    if (procName == QLatin1String("applicationframehost")) {
        struct ChildSearch {
            DWORD hostPid;
            DWORD childPid;
        } search{pid, 0};

        EnumChildWindows(
            hwnd,
            [](HWND child, LPARAM lp) -> BOOL {
                auto* s = reinterpret_cast<ChildSearch*>(lp);
                DWORD cpid = 0;
                GetWindowThreadProcessId(child, &cpid);
                if (cpid != 0 && cpid != s->hostPid) {
                    s->childPid = cpid;
                    return FALSE;
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&search));

        if (search.childPid != 0) {
            const QString childExe = queryProcessPath(search.childPid);
            if (!childExe.isEmpty()) {
                exePath = childExe;
                procName = QFileInfo(childExe).completeBaseName().toLower();
                pid = search.childPid;
            }
        }
    }

    if (procName.isEmpty()) {
        return TRUE;
    }

    macglass::NativeWindowInfo info;
    info.hwnd = reinterpret_cast<quint64>(hwnd);
    info.pid = static_cast<quint32>(pid);
    info.title = std::move(title);
    info.processName = std::move(procName);
    info.exePath = std::move(exePath);
    info.isMinimized = IsIconic(hwnd) != FALSE;
    info.isForeground = (hwnd == ctx->foreground);
    ctx->list->push_back(std::move(info));
    return TRUE;
}

} // namespace
#endif

namespace macglass {

WindowManager::WindowManager(QObject* parent)
    : QObject(parent)
{
}

QVector<NativeWindowInfo> WindowManager::enumerateWindows() const
{
    QVector<NativeWindowInfo> result;
#ifdef _WIN32
    EnumContext ctx;
    ctx.list = &result;
    ctx.selfPid = GetCurrentProcessId();
    ctx.foreground = GetForegroundWindow();
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&ctx));
#endif
    return result;
}

bool WindowManager::focusWindow(quint64 hwndVal) const
{
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }

    if (IsIconic(hwnd)) {
        // 对微信/Electron 等自绘标题栏窗口，先发 SC_RESTORE 再 ShowWindow(SW_RESTORE) 最稳妥
        DWORD_PTR res = 0;
        SendMessageTimeoutW(hwnd, WM_SYSCOMMAND, SC_RESTORE, 0, SMTO_ABORTIFHUNG, 250, &res);
        ShowWindowAsync(hwnd, SW_RESTORE);
        ShowWindow(hwnd, SW_RESTORE);
    } else if (!IsWindowVisible(hwnd)) {
        ShowWindowAsync(hwnd, SW_SHOW);
        ShowWindow(hwnd, SW_SHOW);
    }

    // 解除 Windows 前台锁限制：AttachThreadInput + 轻触 Alt 键
    AllowSetForegroundWindow(ASFW_ANY);
    HWND fg = GetForegroundWindow();
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD curThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != curThread) {
        attached = AttachThreadInput(curThread, fgThread, TRUE) != FALSE;
    }

    BringWindowToTop(hwnd);
    bool ok = SetForegroundWindow(hwnd) != FALSE;
    if (!ok) {
        keybd_event(VK_MENU, 0, KEYEVENTF_EXTENDEDKEY, 0);
        keybd_event(VK_MENU, 0, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
        ok = SetForegroundWindow(hwnd) != FALSE;
    }
    if (attached) {
        AttachThreadInput(curThread, fgThread, FALSE);
    }

    // 微信 (Weixin / WeChat) 兜底：若仍处于最小化或隐藏状态，发 Ctrl+Alt+W 唤醒
    if (IsIconic(hwnd) || !IsWindowVisible(hwnd)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        const QString proc = QFileInfo(queryProcessPath(pid)).completeBaseName().toLower();
        if (proc == QLatin1String("weixin") || proc == QLatin1String("wechat")) {
            keybd_event(VK_CONTROL, 0, 0, 0);
            keybd_event(VK_MENU, 0, 0, 0);
            keybd_event('W', 0, 0, 0);
            keybd_event('W', 0, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
            keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
            ok = true;
        }
    }
    return ok;
#else
    Q_UNUSED(hwndVal);
    return false;
#endif
}

bool WindowManager::minimizeWindow(quint64 hwndVal) const
{
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }
    return ShowWindowAsync(hwnd, SW_MINIMIZE) != FALSE;
#else
    Q_UNUSED(hwndVal);
    return false;
#endif
}

bool WindowManager::closeWindow(quint64 hwndVal) const
{
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(hwndVal));
    if (!hwnd || !IsWindow(hwnd)) {
        return false;
    }
    return PostMessageW(hwnd, WM_CLOSE, 0, 0) != FALSE;
#else
    Q_UNUSED(hwndVal);
    return false;
#endif
}

bool WindowManager::launchTarget(const QString& target) const
{
#ifdef _WIN32
    if (target.isEmpty() || target.startsWith(QLatin1String("__"))) {
        return false;
    }
    const std::wstring wTarget = target.toStdWString();
    HINSTANCE res = ShellExecuteW(nullptr, L"open", wTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(res) > 32;
#else
    Q_UNUSED(target);
    return false;
#endif
}

bool WindowManager::openDownloadsFolder() const
{
    const QString dl = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return launchTarget(dl);
}

bool WindowManager::openPath(const QString& path) const
{
    return launchTarget(path);
}

bool WindowManager::revealInExplorer(const QString& path) const
{
#ifdef _WIN32
    if (path.isEmpty()) {
        return false;
    }
    const QString nativePath = QDir::toNativeSeparators(path);
    const std::wstring params = (QStringLiteral("/select,\"%1\"").arg(nativePath)).toStdWString();
    HINSTANCE res = ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<intptr_t>(res) > 32;
#else
    Q_UNUSED(path);
    return false;
#endif
}

bool WindowManager::openRecycleBin() const
{
    return launchTarget(QStringLiteral("shell:RecycleBinFolder"));
}

bool WindowManager::emptyRecycleBin() const
{
#ifdef _WIN32
    const HRESULT hr = SHEmptyRecycleBinW(nullptr, nullptr, 0);
    return SUCCEEDED(hr);
#else
    return false;
#endif
}

qint64 WindowManager::recycleBinItemCount() const
{
#ifdef _WIN32
    SHQUERYRBINFO info{};
    info.cbSize = sizeof(info);
    if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &info))) {
        return static_cast<qint64>(info.i64NumItems);
    }
#endif
    return 0;
}

bool WindowManager::isForegroundFullscreen() const
{
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) {
        return false;
    }
    wchar_t className[128] = {};
    GetClassNameW(fg, className, static_cast<int>(std::size(className)));
    const QString cls = QString::fromWCharArray(className);
    if (cls == QLatin1String("Progman") || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd") || cls == QLatin1String("Shell_SecondaryTrayWnd")) {
        return false;
    }

    // 1. 普通窗口最大化（IsZoomed）
    if (IsZoomed(fg)) {
        return true;
    }

    // 2. 无边框真全屏（游戏、F11 视频等）
    return isForegroundTrueFullscreen();
#else
    return false;
#endif
}

bool WindowManager::isForegroundTrueFullscreen() const
{
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) {
        return false;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) {
        return false;
    }
    wchar_t className[128] = {};
    GetClassNameW(fg, className, static_cast<int>(std::size(className)));
    const QString cls = QString::fromWCharArray(className);
    if (cls == QLatin1String("Progman") || cls == QLatin1String("WorkerW")
        || cls == QLatin1String("Shell_TrayWnd") || cls == QLatin1String("Shell_SecondaryTrayWnd")) {
        return false;
    }

    RECT rc{};
    if (!GetWindowRect(fg, &rc)) {
        return false;
    }
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) {
        return false;
    }
    return rc.left <= mi.rcMonitor.left + 2
        && rc.top <= mi.rcMonitor.top + 2
        && rc.right >= mi.rcMonitor.right - 2
        && rc.bottom >= mi.rcMonitor.bottom - 2;
#else
    return false;
#endif
}

} // namespace macglass
