import QtQuick
import QtQuick.Effects

// macOS 液态玻璃 & 原版模糊壁纸 Vibrancy 公共面板（纯 GPU 合成，0 卡顿、Win10/11 任意圆角完美裁切）
Item {
    id: surface

    property bool isDark: settingsStore.themeMode !== "light"
    property string glassStyle: settingsStore.glassStyle
    property string variant: "panel"                     // "dock" | "panel" | "popover"
    property real radius: 16
    property color ambientColor: wallpaperBlur ? wallpaperBlur.ambientColor : Qt.rgba(120 / 255, 155 / 255, 220 / 255, 1.0)
    property bool showShadow: true
    property bool nativeBlurActive: false

    // 模糊壁纸 Vibrancy 对齐坐标（弹窗相对当前屏幕左上角的逻辑坐标与屏幕尺寸）
    property bool useWallpaperVibrancy: (variant === "popover" || variant === "panel")
    property real vibX: 0
    property real vibY: 0
    property real vibW: Screen.width
    property real vibH: Screen.height

    readonly property bool isTahoe: true
    readonly property bool hasVibrancy: useWallpaperVibrancy && wallpaperBlur && wallpaperBlur.available

    // 1:1 复刻原版：
    // - Dock：Tahoe 液态透明玻璃
    // - Popover / Panel（菜单栏下拉菜单、控制中心、内存浮窗、关于本机）：模糊壁纸垫底 + 原版 --menu-tint / --panel-bg 半透明遮罩
    readonly property color tintColor: {
        if (variant === "dock") {
            return isDark ? Qt.rgba(24 / 255, 28 / 255, 38 / 255, 0.28)
                          : Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.26)
        }
        if (variant === "popover") {
            if (hasVibrancy) {
                return isDark ? Qt.rgba(34 / 255, 34 / 255, 38 / 255, 0.78)
                              : Qt.rgba(246 / 255, 246 / 255, 248 / 255, 0.82)
            }
            return isDark ? Qt.rgba(38 / 255, 38 / 255, 42 / 255, 0.94)
                          : Qt.rgba(244 / 255, 244 / 255, 246 / 255, 0.95)
        }
        // panel（控制中心 / 关于本机等）
        if (hasVibrancy) {
            return isDark ? Qt.rgba(34 / 255, 34 / 255, 40 / 255, 0.80)
                          : Qt.rgba(244 / 255, 244 / 255, 247 / 255, 0.84)
        }
        return isDark ? Qt.rgba(34 / 255, 34 / 255, 38 / 255, 0.96)
                      : Qt.rgba(245 / 255, 245 / 255, 247 / 255, 0.96)
    }

    readonly property color borderColor: {
        if (variant === "dock") {
            return isDark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.52)
        }
        return isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.14)
    }

    // 0. Vibrancy 合成源：壁纸模糊层 + 半透明底色 + 顶部微光合并后再做一次圆角遮罩，彻底消除圆角处壁纸漏边/锯齿
    Item {
        id: vibSource
        anchors.fill: parent
        visible: false
        clip: true

        Image {
            x: -surface.vibX
            y: -surface.vibY
            width: Math.max(1, surface.vibW)
            height: Math.max(1, surface.vibH)
            source: surface.hasVibrancy ? wallpaperBlur.imageUrl : ""
            fillMode: Image.PreserveAspectCrop
            smooth: true
            cache: true
        }

        Rectangle {
            anchors.fill: parent
            color: surface.tintColor
            Behavior on color { ColorAnimation { duration: 180 } }
        }

        Rectangle {
            anchors.fill: parent
            opacity: 0.65
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: surface.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.48)
                }
                GradientStop {
                    position: 0.30
                    color: surface.isDark
                           ? Qt.rgba(surface.ambientColor.r, surface.ambientColor.g, surface.ambientColor.b, 0.06)
                           : Qt.rgba(1, 1, 1, 0.06)
                }
                GradientStop { position: 0.62; color: Qt.rgba(1, 1, 1, 0.0) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }
    }

    Rectangle {
        id: vibMask
        anchors.fill: parent
        radius: surface.radius
        visible: false
        antialiasing: true
        layer.enabled: true
        layer.smooth: true
    }

    MultiEffect {
        visible: surface.hasVibrancy
        anchors.fill: parent
        source: vibSource
        maskEnabled: true
        maskSource: vibMask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }

    // 1. 非 Vibrancy 模式（Dock 或无壁纸回退）直接绘制圆角玻璃底板
    Rectangle {
        id: baseRect
        visible: !surface.hasVibrancy
        anchors.fill: parent
        radius: surface.radius
        color: surface.tintColor
        border.width: surface.variant === "dock" ? 1 : 0
        border.color: surface.borderColor
        clip: true
        antialiasing: true

        Behavior on color { ColorAnimation { duration: 180 } }
        Behavior on border.color { ColorAnimation { duration: 180 } }

        // 2. Tahoe 液态透明折射环境光层
        Rectangle {
            anchors.fill: parent
            radius: surface.radius
            opacity: surface.variant === "dock" ? 1.0 : 0.65
            antialiasing: true

            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: surface.isDark
                           ? Qt.rgba(1, 1, 1, surface.variant === "dock" ? 0.15 : 0.08)
                           : Qt.rgba(1, 1, 1, surface.variant === "dock" ? 0.42 : 0.48)
                }
                GradientStop {
                    position: 0.30
                    color: surface.isDark
                           ? Qt.rgba(surface.ambientColor.r, surface.ambientColor.g, surface.ambientColor.b, surface.variant === "dock" ? 0.08 : 0.06)
                           : Qt.rgba(1, 1, 1, 0.06)
                }
                GradientStop {
                    position: 0.62
                    color: Qt.rgba(1, 1, 1, 0.0)
                }
                GradientStop {
                    position: 1.0
                    color: surface.variant === "dock"
                           ? (surface.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.22))
                           : Qt.rgba(1, 1, 1, 0.0)
                }
            }
        }
    }
}
