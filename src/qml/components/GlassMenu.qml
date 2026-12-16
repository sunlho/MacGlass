import QtQuick
import QtQuick.Controls

// 统一 macOS 27 液态玻璃上下文/下拉菜单（自动跟随深浅主题与壁纸 Vibrancy 模糊对齐）
Menu {
    id: glassMenu

    property bool isDark: settingsStore.themeMode !== "light"
    property int minMenuWidth: 204

    // 模糊壁纸 Vibrancy 坐标对齐（全屏/顶栏窗口默认 0,0；Dock 窗口传入相对屏幕偏移）
    property Item vibContentItem: Window.contentItem
    property real vibOriginX: 0
    property real vibOriginY: 0
    property real vibW: Screen.width
    property real vibH: Screen.height
    property real vibX: 0
    property real vibY: 0

    padding: 5
    topPadding: 5
    bottomPadding: 5
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onAboutToShow: {
        currentIndex = -1
        var pt = (parent && vibContentItem) ? parent.mapToItem(vibContentItem, x, y) : Qt.point(x, y)
        vibX = vibOriginX + pt.x
        vibY = vibOriginY + pt.y
    }
    onOpened: currentIndex = -1
    onClosed: currentIndex = -1

    background: GlassSurface {
        implicitWidth: glassMenu.minMenuWidth
        isDark: glassMenu.isDark
        variant: "popover"
        vibX: glassMenu.vibX
        vibY: glassMenu.vibY
        vibW: glassMenu.vibW
        vibH: glassMenu.vibH
        radius: 11
    }
}
