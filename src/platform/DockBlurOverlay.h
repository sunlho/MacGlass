#pragma once

#include <QObject>
#include <QWindow>

namespace macglass {

// 1:1 复刻原版 services/win32-bridge-dockblur.cs：
// 一个无焦点、鼠标穿透、不进任务栏的纯 Win32 实时模糊窗口，紧贴在 Dock 窗口正下方一层，
// 利用 Windows DWM ACCENT_ENABLE_BLURBEHIND 实时模糊底下的壁纸和普通窗口。
class DockBlurOverlay : public QObject {
    Q_OBJECT

public:
    explicit DockBlurOverlay(QObject* parent = nullptr);
    ~DockBlurOverlay() override;

    // 传入 Dock 窗口及玻璃底板在 Dock 窗口内的逻辑坐标 (DIP) 与圆角半径
    Q_INVOKABLE void syncToSlab(QWindow* dockWindow, qreal slabX, qreal slabY,
                                qreal slabW, qreal slabH, qreal radiusDip);
    Q_INVOKABLE void hide();

private:
    bool ensureCreated();
    void destroyWindow();

    void* m_hwnd = nullptr;
    bool m_shown = false;
    int m_lastL = 0;
    int m_lastT = 0;
    int m_lastW = 0;
    int m_lastH = 0;
};

} // namespace macglass
