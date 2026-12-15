#include "platform/DockBlurOverlay.h"

#include <QScreen>
#include <algorithm>
#include <cmath>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>

namespace {

constexpr wchar_t kBlurWndClass[] = L"MacGlassDockBlurOverlayClass";

struct AccentPolicy {
    int AccentState;
    int AccentFlags;
    int GradientColor;
    int AnimationId;
};

struct WindowCompositionAttribData {
    int Attrib;
    PVOID pvData;
    SIZE_T cbData;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttribData*);

LRESULT CALLBACK blurWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) {
        HDC hdc = reinterpret_cast<HDC>(wp);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        // GDI 纯黑像素 alpha=0，配合 ACCENT_ENABLE_BLURBEHIND 整块透出 DWM 实时模糊
        FillRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        return 1;
    }
    if (msg == WM_MOUSEACTIVATE) {
        return MA_NOACTIVATE;
    }
    if (msg == WM_NCHITTEST) {
        return HTTRANSPARENT;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ensureBlurClassRegistered()
{
    static bool registered = false;
    if (registered) {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = blurWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kBlurWndClass;
    RegisterClassExW(&wc);
    registered = true;
}

} // namespace
#endif

namespace macglass {

DockBlurOverlay::DockBlurOverlay(QObject* parent)
    : QObject(parent)
{
}

DockBlurOverlay::~DockBlurOverlay()
{
    destroyWindow();
}

bool DockBlurOverlay::ensureCreated()
{
#ifdef _WIN32
    if (m_hwnd && IsWindow(static_cast<HWND>(m_hwnd))) {
        return true;
    }
    ensureBlurClassRegistered();

    // 严格遵守原版注释：不能加 WS_EX_LAYERED，否则 DWM 模糊失效变纯黑
    // 不硬编码 WS_EX_TOPMOST，由 SetWindowPos(m_hwnd, ownerHwnd, ...) 自动紧贴目标窗口正下方（兼容置顶 Dock/MenuBar 与普通 Settings 窗）
    const DWORD exStyle = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
    HWND hwnd = CreateWindowExW(
        exStyle,
        kBlurWndClass,
        L"",
        WS_POPUP,
        -32000, -32000, 4, 4,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) {
        return false;
    }

    // Windows 11 系统圆角 + 去掉系统描边
    int roundPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &roundPref, sizeof(roundPref));
    int noBorder = static_cast<int>(0xFFFFFFFEu); // DWMWA_COLOR_NONE
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &noBorder, sizeof(noBorder));

    // 开启系统级 DWM 实时模糊（ACCENT_ENABLE_BLURBEHIND = 3）
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        if (auto fn = reinterpret_cast<SetWindowCompositionAttributeFn>(
                GetProcAddress(user32, "SetWindowCompositionAttribute"))) {
            AccentPolicy policy{3 /* ACCENT_ENABLE_BLURBEHIND */, 0, 0, 0};
            WindowCompositionAttribData data{19 /* WCA_ACCENT_POLICY */, &policy, sizeof(policy)};
            fn(hwnd, &data);
        }
    }

    m_hwnd = hwnd;
    m_shown = false;
    return true;
#else
    return false;
#endif
}

void DockBlurOverlay::destroyWindow()
{
#ifdef _WIN32
    if (m_hwnd) {
        DestroyWindow(static_cast<HWND>(m_hwnd));
        m_hwnd = nullptr;
        m_shown = false;
    }
#endif
}

void DockBlurOverlay::hide()
{
#ifdef _WIN32
    if (m_hwnd && m_shown) {
        ShowWindow(static_cast<HWND>(m_hwnd), SW_HIDE);
        m_shown = false;
    }
#endif
}

void DockBlurOverlay::syncToSlab(QWindow* dockWindow, qreal slabX, qreal slabY,
                                 qreal slabW, qreal slabH, qreal radiusDip)
{
#ifdef _WIN32
    if (!dockWindow || !dockWindow->isVisible() || slabW < 20.0 || slabH < 8.0) {
        hide();
        return;
    }
    HWND dockHwnd = reinterpret_cast<HWND>(dockWindow->winId());
    if (!dockHwnd || !IsWindow(dockHwnd) || !IsWindowVisible(dockHwnd)) {
        hide();
        return;
    }
    if (!ensureCreated()) {
        return;
    }

    // 使用 Dock 窗口真实物理像素起点 + DPR 换算，保证高 DPI 下 100% 像素级对齐
    RECT dockRc{};
    if (!GetWindowRect(dockHwnd, &dockRc)) {
        return;
    }
    const qreal dpr = dockWindow->devicePixelRatio();
    int l = dockRc.left + static_cast<int>(std::lround(slabX * dpr));
    int t = dockRc.top + static_cast<int>(std::lround(slabY * dpr));
    int w = static_cast<int>(std::lround(slabW * dpr));
    int h = static_cast<int>(std::lround(slabH * dpr));
    const int radPx = static_cast<int>(std::lround(radiusDip * dpr));

    // 如果底板已经滑出屏幕底边，自动隐藏模糊窗
    if (const QScreen* scr = dockWindow->screen()) {
        const int screenBottomPx = static_cast<int>(std::lround((scr->geometry().y() + scr->geometry().height()) * dpr));
        if (t >= screenBottomPx - 2) {
            hide();
            return;
        }
    }

    // 原版几何内缩公式：让 Win11 8px 圆角完全落进程序坞大圆角内，四角绝不露灰黑毛边
    const int inset = std::max(2, static_cast<int>(std::ceil(0.3 * (radPx - 8))) + 1);
    l += inset;
    t += inset;
    w -= inset * 2;
    h -= inset * 2;
    if (w < 12 || h < 6) {
        hide();
        return;
    }

    // 仅当同一 Z-order（已紧贴 owner 正下方）且几何完全不变时才跳过重排；
    // 从别的窗口切回非置顶窗口（如 SettingsWindow）时，GW_HWNDNEXT 不再是 m_hwnd，必须立刻把模糊层拉回其正下方
    const bool ownerTopmost = (GetWindowLongPtrW(dockHwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    const bool selfTopmost = (GetWindowLongPtrW(static_cast<HWND>(m_hwnd), GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    const bool zOrderAligned = (GetWindow(dockHwnd, GW_HWNDNEXT) == static_cast<HWND>(m_hwnd));
    if (m_shown && zOrderAligned && ownerTopmost == selfTopmost
        && l == m_lastL && t == m_lastT && w == m_lastW && h == m_lastH) {
        return;
    }
    m_lastL = l;
    m_lastT = t;
    m_lastW = w;
    m_lastH = h;

    if (ownerTopmost != selfTopmost) {
        SetWindowPos(
            static_cast<HWND>(m_hwnd),
            ownerTopmost ? HWND_TOPMOST : HWND_NOTOPMOST,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    SetWindowPos(
        static_cast<HWND>(m_hwnd),
        dockHwnd,
        l, t, w, h,
        SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
    m_shown = true;
#else
    Q_UNUSED(dockWindow);
    Q_UNUSED(slabX);
    Q_UNUSED(slabY);
    Q_UNUSED(slabW);
    Q_UNUSED(slabH);
    Q_UNUSED(radiusDip);
#endif
}

} // namespace macglass
