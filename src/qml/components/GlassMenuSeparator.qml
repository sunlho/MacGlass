import QtQuick
import QtQuick.Controls

// 统一 macOS 27 液态玻璃菜单分隔线（隐藏时 0 像素占位）
MenuSeparator {
    id: sep

    property bool isDark: settingsStore.themeMode !== "light"

    topPadding: visible ? 4 : 0
    bottomPadding: visible ? 4 : 0
    leftPadding: 8
    rightPadding: 8
    implicitHeight: visible ? 9 : 0
    height: visible ? implicitHeight : 0

    contentItem: Rectangle {
        implicitWidth: 180
        implicitHeight: sep.visible ? 1 : 0
        color: sep.isDark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.10)
    }
}
