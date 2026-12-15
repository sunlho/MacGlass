#include "platform/Win32Window.h"

#include <QGuiApplication>
#include <QScreen>
#include <QVariantMap>
#include <cmath>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>

namespace {

enum ACCENT_STATE {
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_GRADIENT = 1,
    ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4
};

struct ACCENT_POLICY {
    int AccentState;
    int AccentFlags;
    int GradientColor;
    int AnimationId;
};

struct WINDOWCOMPOSITIONATTRIBDATA {
    int Attrib;
    PVOID pvData;
    SIZE_T cbData;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WINDOWCOMPOSITIONATTRIBDATA*);

void enableAcrylicBlur(HWND hwnd)
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) {
        return;
    }
    auto fn = reinterpret_cast<SetWindowCompositionAttributeFn>(
        GetProcAddress(user32, "SetWindowCompositionAttribute"));
    if (!fn) {
        return;
    }

    ACCENT_POLICY policy{};
    policy.AccentState = ACCENT_ENABLE_ACRYLICBLURBEHIND;
    policy.AccentFlags = 2;
    // ABGR: 轻微深色磨砂底，保证白色文字清晰可读
    policy.GradientColor = static_cast<int>(0x661C1C1E);

    WINDOWCOMPOSITIONATTRIBDATA data{};
    data.Attrib = 19; // WCA_ACCENT_POLICY
    data.pvData = &policy;
    data.cbData = sizeof(policy);
    fn(hwnd, &data);
}

} // namespace
#endif

namespace macglass {

Win32Window::Win32Window(QObject* parent)
    : QObject(parent)
{
}

void Win32Window::applyShellOverlayStyle(QWindow* window, bool enableBlur)
{
#ifdef _WIN32
    if (!window) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }

    // 作为桌面外壳浮层：不出现在 Alt+Tab 和任务栏，置顶显示
    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    exStyle |= WS_EX_TOOLWINDOW;
    exStyle &= ~WS_EX_APPWINDOW;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);

    // Windows 11 圆角偏好（Win10 上自动忽略）
    constexpr DWORD kDwmwaWindowCornerPreference = 33;
    constexpr DWORD kDwmwcpRound = 2;
    DwmSetWindowAttribute(hwnd, kDwmwaWindowCornerPreference, &kDwmwcpRound, sizeof(kDwmwcpRound));

    if (enableBlur) {
        enableAcrylicBlur(hwnd);
    }

    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#else
    Q_UNUSED(window);
    Q_UNUSED(enableBlur);
#endif
}

void Win32Window::setClickThrough(QWindow* window, bool enabled)
{
#ifdef _WIN32
    if (!window) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const bool currentlyTransparent = (exStyle & WS_EX_TRANSPARENT) != 0;
    if (currentlyTransparent == enabled) {
        return;
    }
    if (enabled) {
        exStyle |= WS_EX_TRANSPARENT | WS_EX_LAYERED;
    } else {
        exStyle &= ~WS_EX_TRANSPARENT;
    }
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
#else
    Q_UNUSED(window);
    Q_UNUSED(enabled);
#endif
}

bool Win32Window::syncDockPointerHitTest(QWindow* window, qreal activeLeft, qreal activeTop,
                                         qreal activeRight, qreal activeBottom, bool forceInteractive)
{
#ifdef _WIN32
    if (!window || !window->isVisible()) {
        return false;
    }
    if (forceInteractive) {
        setClickThrough(window, false);
        return true;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return false;
    }

    POINT pt{};
    RECT rc{};
    if (!GetCursorPos(&pt) || !GetWindowRect(hwnd, &rc)) {
        return false;
    }

    const qreal dpr = window->devicePixelRatio();
    const qreal localX = (pt.x - rc.left) / dpr;
    const qreal localY = (pt.y - rc.top) / dpr;
    const bool inside = (localX >= activeLeft && localX <= activeRight
                         && localY >= activeTop && localY <= activeBottom);
    setClickThrough(window, !inside);
    return inside;
#else
    Q_UNUSED(window);
    Q_UNUSED(activeLeft);
    Q_UNUSED(activeTop);
    Q_UNUSED(activeRight);
    Q_UNUSED(activeBottom);
    Q_UNUSED(forceInteractive);
    return false;
#endif
}

bool Win32Window::syncMultiRectHitTest(QWindow* window, const QVariantList& rects, bool forceInteractive)
{
#ifdef _WIN32
    if (!window || !window->isVisible()) {
        return false;
    }
    if (forceInteractive) {
        setClickThrough(window, false);
        return true;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return false;
    }

    POINT pt{};
    RECT rc{};
    if (!GetCursorPos(&pt) || !GetWindowRect(hwnd, &rc)) {
        return false;
    }

    const qreal dpr = window->devicePixelRatio();
    const qreal localX = (pt.x - rc.left) / dpr;
    const qreal localY = (pt.y - rc.top) / dpr;

    bool inside = false;
    for (const QVariant& item : rects) {
        const QVariantMap r = item.toMap();
        const qreal l = r.value(QStringLiteral("left")).toReal();
        const qreal t = r.value(QStringLiteral("top")).toReal();
        const qreal ri = r.value(QStringLiteral("right")).toReal();
        const qreal b = r.value(QStringLiteral("bottom")).toReal();
        if (localX >= l && localX <= ri && localY >= t && localY <= b) {
            inside = true;
            break;
        }
    }
    setClickThrough(window, !inside);
    return inside;
#else
    Q_UNUSED(window);
    Q_UNUSED(rects);
    Q_UNUSED(forceInteractive);
    return false;
#endif
}

bool Win32Window::syncMenuBarHitTest(QWindow* window, qreal barHeight,
                                     qreal islLeft, qreal islTop, qreal islRight, qreal islBottom,
                                     bool forceInteractive)
{
#ifdef _WIN32
    if (!window || !window->isVisible()) {
        return false;
    }
    if (forceInteractive) {
        setClickThrough(window, false);
        return true;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return false;
    }

    POINT pt{};
    RECT rc{};
    if (!GetCursorPos(&pt) || !GetWindowRect(hwnd, &rc)) {
        return false;
    }

    const qreal dpr = window->devicePixelRatio();
    const qreal localX = (pt.x - rc.left) / dpr;
    const qreal localY = (pt.y - rc.top) / dpr;

    const bool inBar = (localX >= 0 && localX <= window->width() && localY >= 0 && localY <= barHeight);
    const bool inIsland = (localX >= islLeft && localX <= islRight && localY >= islTop && localY <= islBottom);
    const bool inside = inBar || inIsland;
    setClickThrough(window, !inside);
    return inside;
#else
    Q_UNUSED(window);
    Q_UNUSED(barHeight);
    Q_UNUSED(islLeft);
    Q_UNUSED(islTop);
    Q_UNUSED(islRight);
    Q_UNUSED(islBottom);
    Q_UNUSED(forceInteractive);
    return false;
#endif
}

bool Win32Window::isCursorAtBottomEdge(QWindow* window, int edgePx) const
{
#ifdef _WIN32
    if (!window) {
        return false;
    }
    POINT pt{};
    if (!GetCursorPos(&pt)) {
        return false;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
                        : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) {
        return false;
    }
    const int monW = mi.rcMonitor.right - mi.rcMonitor.left;
    const int marginX = static_cast<int>(monW * 0.12);
    return pt.x >= mi.rcMonitor.left + marginX
        && pt.x <= mi.rcMonitor.right - marginX
        && pt.y >= mi.rcMonitor.bottom - edgePx
        && pt.y <= mi.rcMonitor.bottom;
#else
    Q_UNUSED(window);
    Q_UNUSED(edgePx);
    return false;
#endif
}

bool Win32Window::isCursorAtTopEdge(QWindow* window, int edgePx) const
{
#ifdef _WIN32
    if (!window) {
        return false;
    }
    POINT pt{};
    if (!GetCursorPos(&pt)) {
        return false;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    HMONITOR mon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
                        : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(mon, &mi)) {
        return false;
    }
    return pt.x >= mi.rcMonitor.left
        && pt.x <= mi.rcMonitor.right
        && pt.y >= mi.rcMonitor.top
        && pt.y <= mi.rcMonitor.top + edgePx;
#else
    Q_UNUSED(window);
    Q_UNUSED(edgePx);
    return false;
#endif
}

int Win32Window::screenIndexAtBottomEdge(int edgePx) const
{
#ifdef _WIN32
    POINT pt{};
    if (!GetCursorPos(&pt)) {
        return -1;
    }
    const auto screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        const QScreen* scr = screens[i];
        if (!scr) {
            continue;
        }
        const qreal dpr = scr->devicePixelRatio();
        const QRect g = scr->geometry();
        const int left = static_cast<int>(std::lround(g.x() * dpr));
        const int right = static_cast<int>(std::lround((g.x() + g.width()) * dpr));
        const int bottom = static_cast<int>(std::lround((g.y() + g.height()) * dpr));
        const int marginX = static_cast<int>((right - left) * 0.12);
        if (pt.x >= left + marginX && pt.x <= right - marginX
            && pt.y >= bottom - edgePx && pt.y <= bottom) {
            return i;
        }
    }
#else
    Q_UNUSED(edgePx);
#endif
    return -1;
}

bool Win32Window::isAnyMouseButtonDown() const
{
#ifdef _WIN32
    return ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0)
        || ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
#else
    return false;
#endif
}

bool Win32Window::isCursorInsideWindow(QWindow* window) const
{
#ifdef _WIN32
    if (!window || !window->isVisible()) {
        return false;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return false;
    }
    POINT pt{};
    RECT rc{};
    if (!GetCursorPos(&pt) || !GetWindowRect(hwnd, &rc)) {
        return false;
    }
    return pt.x >= rc.left && pt.x < rc.right && pt.y >= rc.top && pt.y < rc.bottom;
#else
    Q_UNUSED(window);
    return false;
#endif
}

} // namespace macglass
