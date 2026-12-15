#pragma once

#include <QObject>
#include <QVariantList>
#include <QWindow>

namespace macglass {

class Win32Window : public QObject {
    Q_OBJECT

public:
    explicit Win32Window(QObject* parent = nullptr);

    Q_INVOKABLE void applyShellOverlayStyle(QWindow* window, bool enableBlur = true);
    Q_INVOKABLE void setWindowAcrylicBlur(QWindow* window, bool enabled, bool isDark, int radiusDip = 16);
    Q_INVOKABLE void setClickThrough(QWindow* window, bool enabled);
    // 轮询全局鼠标位置并控制 Dock 透明留白区域自动穿透；返回鼠标是否在活跃热区内
    Q_INVOKABLE bool syncDockPointerHitTest(QWindow* window, qreal activeLeft, qreal activeTop,
                                            qreal activeRight, qreal activeBottom, bool forceInteractive);
    // 多独立矩形热区穿透检测（如 Dock 本体 + 悬浮弹窗/扇形各行各自独立成块，中间及两侧空白 100% 穿透）
    Q_INVOKABLE bool syncMultiRectHitTest(QWindow* window, const QVariantList& rects, bool forceInteractive);
    // 顶部菜单栏 + 灵动岛精准双矩形热区检测：只在 24px 菜单栏或灵动岛实际胶囊内拦截鼠标，其余区域（含灵动岛左下/右下）100% 穿透
    Q_INVOKABLE bool syncMenuBarHitTest(QWindow* window, qreal barHeight,
                                        qreal islLeft, qreal islTop, qreal islRight, qreal islBottom,
                                        bool forceInteractive);
    // 检测鼠标是否碰到 Dock 所在屏幕的最底边 6px（用于自动隐藏时呼出）
    Q_INVOKABLE bool isCursorAtBottomEdge(QWindow* window, int edgePx = 6) const;
    // 检测鼠标是否碰到 MenuBar 所在屏幕的最顶边 4px（用于最大化自动收起时呼出）
    Q_INVOKABLE bool isCursorAtTopEdge(QWindow* window, int edgePx = 4) const;
    // 多显示器：检测鼠标是否碰到任意一块屏幕的底边，返回对应 QGuiApplication::screens() 索引（未碰到返回 -1）
    Q_INVOKABLE int screenIndexAtBottomEdge(int edgePx = 6) const;
    // 检测鼠标左键/右键当前是否按下（用于灵动岛穿透状态下点击外部自动收起）
    Q_INVOKABLE bool isAnyMouseButtonDown() const;
    // 检测全局鼠标指针是否在指定窗口矩形内（用于点击屏幕下半部分时自动关闭菜单栏下拉菜单）
    Q_INVOKABLE bool isCursorInsideWindow(QWindow* window) const;
};

} // namespace macglass
