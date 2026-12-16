import QtQuick
import QtQuick.Controls

// 统一 macOS 27 液态玻璃菜单项（仅悬停时圆角高亮、零粘滞高亮、隐藏项 0 像素占位）
MenuItem {
    id: item

    property bool isDark: settingsStore.themeMode !== "light"
    property string shortcutText: ""
    property bool danger: false

    implicitWidth: 194
    implicitHeight: visible ? 28 : 0
    height: visible ? implicitHeight : 0
    padding: 0
    leftPadding: 10
    rightPadding: 10
    topPadding: 0
    bottomPadding: 0
    topInset: 0
    bottomInset: 0
    hoverEnabled: true

    readonly property bool isHot: hovered && enabled
    readonly property color accentColor: isDark ? "#0A84FF" : "#0A64D8"

    contentItem: Row {
        spacing: 12
        height: item.height

        Text {
            text: item.text
            width: Math.max(0, parent.width - (shortcutLabel.visible ? shortcutLabel.implicitWidth + 12 : 0))
            height: parent.height
            elide: Text.ElideRight
            font.family: "Microsoft YaHei UI"
            font.pixelSize: 13
            color: !item.enabled
                   ? (item.isDark ? Qt.rgba(1, 1, 1, 0.35) : Qt.rgba(0, 0, 0, 0.34))
                   : (item.isHot
                      ? "#FFFFFF"
                      : (item.danger
                         ? (item.isDark ? "#FF6961" : "#D93025")
                         : (item.isDark ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(0, 0, 0, 0.86))))
            verticalAlignment: Text.AlignVCenter
        }

        Text {
            id: shortcutLabel
            visible: item.shortcutText.length > 0
            text: item.shortcutText
            height: parent.height
            font.family: "Microsoft YaHei UI"
            font.pixelSize: 12
            color: item.isHot
                   ? Qt.rgba(1, 1, 1, 0.84)
                   : (item.isDark ? Qt.rgba(1, 1, 1, 0.42) : Qt.rgba(0, 0, 0, 0.42))
            verticalAlignment: Text.AlignVCenter
        }
    }

    background: Rectangle {
        radius: 6
        color: item.isHot ? (item.danger ? "#E53935" : item.accentColor) : "transparent"
    }
}
