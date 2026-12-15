import QtQuick
import QtQuick.Controls

// 统一 macOS 27 液态玻璃上下文/下拉菜单（自动跟随深浅主题与 Tahoe/Classic 质感）
Menu {
    id: glassMenu

    property bool isDark: settingsStore.themeMode !== "light"
    property int minMenuWidth: 196

    padding: 5
    topPadding: 5
    bottomPadding: 5
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onOpened: currentIndex = -1
    onClosed: currentIndex = -1

    background: GlassSurface {
        implicitWidth: glassMenu.minMenuWidth
        isDark: glassMenu.isDark
        variant: "popover"
        radius: 11
    }
}
