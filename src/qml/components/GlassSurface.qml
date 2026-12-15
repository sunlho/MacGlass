import QtQuick

// macOS 26 Tahoe 液态透明玻璃 & 经典毛玻璃公共材质面板（纯 GPU 合成，零帧率抖动）
Item {
    id: surface

    property bool isDark: settingsStore.themeMode !== "light"
    property string glassStyle: settingsStore.glassStyle // "tahoe" | "classic"
    property string variant: "panel"                     // "dock" | "panel" | "popover"
    property real radius: 16
    property color ambientColor: Qt.rgba(120 / 255, 155 / 255, 220 / 255, 1.0)
    property bool showShadow: true

    readonly property bool isTahoe: glassStyle !== "classic"

    // 根据变体 + 质感 + 深浅色推导基础底色
    readonly property color tintColor: {
        if (variant === "dock") {
            if (isTahoe) {
                return isDark ? Qt.rgba(24 / 255, 28 / 255, 38 / 255, 0.28)
                              : Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.26)
            }
            return isDark ? Qt.rgba(28 / 255, 28 / 255, 32 / 255, 0.58)
                          : Qt.rgba(250 / 255, 250 / 255, 252 / 255, 0.56)
        }
        if (variant === "popover") {
            if (isTahoe) {
                return isDark ? Qt.rgba(26 / 255, 30 / 255, 42 / 255, 0.88)
                              : Qt.rgba(242 / 255, 245 / 255, 250 / 255, 0.80)
            }
            return isDark ? Qt.rgba(36 / 255, 36 / 255, 42 / 255, 0.95)
                          : Qt.rgba(242 / 255, 244 / 255, 248 / 255, 0.88)
        }
        // panel
        if (isTahoe) {
            return isDark ? Qt.rgba(24 / 255, 28 / 255, 40 / 255, 0.86)
                          : Qt.rgba(244 / 255, 247 / 255, 252 / 255, 0.80)
        }
        return isDark ? Qt.rgba(30 / 255, 34 / 255, 44 / 255, 0.94)
                      : Qt.rgba(242 / 255, 244 / 255, 248 / 255, 0.88)
    }

    readonly property color borderColor: {
        if (isTahoe) {
            if (isDark) {
                return Qt.rgba(1, 1, 1, variant === "dock" ? 0.18 : 0.22)
            }
            // 浅色弹窗采用 macOS 经典“外细灰描边 + 内白高光环”，避免白底白边显得死白模糊
            return variant === "dock" ? Qt.rgba(1, 1, 1, 0.52)
                                      : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.14)
        }
        return isDark ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(0, 0, 0, 0.13)
    }

    // 1. 主玻璃底板（不使用无模糊外扩矩形模拟投影，避免出现一圈生硬的透明黑边）
    Rectangle {
        id: baseRect
        anchors.fill: parent
        radius: surface.radius
        color: surface.tintColor
        border.width: 1
        border.color: surface.borderColor
        clip: true
        antialiasing: true

        Behavior on color { ColorAnimation { duration: 180 } }
        Behavior on border.color { ColorAnimation { duration: 180 } }

        // 2. Tahoe 液态透明折射环境光层（顶部冷白泛光 + 底部次级反光）
        Rectangle {
            anchors.fill: parent
            radius: surface.radius
            opacity: surface.isTahoe ? 1.0 : 0.0
            visible: opacity > 0.01
            antialiasing: true
            Behavior on opacity { NumberAnimation { duration: 200 } }

            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: surface.isDark
                           ? Qt.rgba(1, 1, 1, surface.variant === "dock" ? 0.15 : 0.14)
                           : Qt.rgba(1, 1, 1, surface.variant === "dock" ? 0.42 : 0.28)
                }
                GradientStop {
                    position: 0.26
                    color: surface.isDark
                           ? Qt.rgba(surface.ambientColor.r, surface.ambientColor.g, surface.ambientColor.b, 0.08)
                           : Qt.rgba(1, 1, 1, 0.08)
                }
                GradientStop {
                    position: 0.58
                    color: Qt.rgba(1, 1, 1, 0.0)
                }
                GradientStop {
                    position: 1.0
                    color: surface.isDark
                           ? Qt.rgba(1, 1, 1, 0.08)
                           : (surface.variant === "dock" ? Qt.rgba(1, 1, 1, 0.22)
                                                         : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.04))
                }
            }
        }

        // 3. 经典毛玻璃单层柔和顶光
        Rectangle {
            anchors.fill: parent
            radius: surface.radius
            opacity: surface.isTahoe ? 0.0 : 1.0
            visible: opacity > 0.01
            antialiasing: true
            Behavior on opacity { NumberAnimation { duration: 200 } }

            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, surface.isDark ? 0.09 : 0.30) }
                GradientStop { position: 0.38; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }

        // 4. Tahoe 内层 1px 柔和折射轮廓环（浅色弹窗为亮白内高光，与外层细灰边形成经典立体玻璃轮廓）
        Rectangle {
            visible: surface.isTahoe
            anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, surface.radius - 1)
            color: "transparent"
            border.width: 1
            border.color: surface.isDark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(1, 1, 1, 0.62)
            antialiasing: true
        }
    }
}
