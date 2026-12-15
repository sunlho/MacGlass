import QtQuick
import QtQuick.Controls

// 统一 macOS 27 液态玻璃菜单项（仅悬停时蓝色圆角高亮，零粘滞高亮）
MenuItem {
    id: item

    property bool isDark: settingsStore.themeMode !== "light"
    property string shortcutText: ""
    property bool danger: false

    implicitHeight: 28
    leftPadding: 10
    rightPadding: 10
    topPadding: 0
    bottomPadding: 0

    readonly property bool isHot: hovered && enabled

    contentItem: Row {
        spacing: 12
        width: parent.width - item.leftPadding - item.rightPadding

        Text {
            text: item.text
            width: parent.width - (shortcutLabel.visible ? shortcutLabel.implicitWidth + 12 : 0)
            elide: Text.ElideRight
            font.family: "Microsoft YaHei UI"
            font.pixelSize: 13
            color: !item.enabled
                   ? (item.isDark ? Qt.rgba(1, 1, 1, 0.34) : Qt.rgba(0, 0, 0, 0.32))
                   : (item.isHot
                      ? "#ffffff"
                      : (item.danger
                         ? (item.isDark ? "#ff6961" : "#d93025")
                         : (item.isDark ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(0, 0, 0, 0.86))))
            verticalAlignment: Text.AlignVCenter
            height: 28
        }

        Text {
            id: shortcutLabel
            visible: item.shortcutText.length > 0
            text: item.shortcutText
            font.family: "Microsoft YaHei UI"
            font.pixelSize: 12
            color: item.isHot
                   ? Qt.rgba(1, 1, 1, 0.84)
                   : (item.isDark ? Qt.rgba(1, 1, 1, 0.42) : Qt.rgba(0, 0, 0, 0.42))
            verticalAlignment: Text.AlignVCenter
            height: 28
        }
    }

    background: Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        radius: 6
        color: item.isHot ? (item.danger ? "#e53935" : "#0a84ff") : "transparent"
    }
}
