import QtQuick

// 液态玻璃按钮组件（对应原版 .glass-btn，带按压缩放与高亮微动效）
Item {
    id: btn

    property string text: ""
    property bool active: false
    property bool isDark: settingsStore.themeMode !== "light"
    property bool isTahoe: settingsStore.glassStyle !== "classic"
    property int fontSize: 12
    property real radius: 9

    signal clicked()

    implicitWidth: Math.max(56, label.implicitWidth + 24)
    implicitHeight: 28

    scale: ma.pressed ? 0.96 : 1.0
    Behavior on scale { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }

    Rectangle {
        anchors.fill: parent
        radius: btn.radius
        antialiasing: true
        color: {
            if (btn.active) {
                return ma.containsMouse ? "#1b8fff" : "#0a84ff"
            }
            if (btn.isDark) {
                if (ma.containsMouse) return Qt.rgba(1, 1, 1, btn.isTahoe ? 0.22 : 0.18)
                return Qt.rgba(1, 1, 1, btn.isTahoe ? 0.12 : 0.10)
            }
            if (ma.containsMouse) return Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.12)
            return Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.065)
        }
        border.width: 1
        border.color: {
            if (btn.active) {
                return Qt.rgba(147 / 255, 197 / 255, 253 / 255, 0.55)
            }
            return btn.isDark
                   ? Qt.rgba(1, 1, 1, btn.isTahoe ? 0.20 : 0.12)
                   : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.12)
        }

        Behavior on color { ColorAnimation { duration: 130 } }

        // 顶部 1px 细微高光
        Rectangle {
            visible: btn.isTahoe
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            anchors.topMargin: 1
            height: 1
            color: btn.active ? Qt.rgba(1, 1, 1, 0.35)
                              : (btn.isDark ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.65))
        }

        Text {
            id: label
            anchors.centerIn: parent
            text: btn.text
            font.family: "Microsoft YaHei UI"
            font.pixelSize: btn.fontSize
            font.weight: btn.active ? Font.DemiBold : Font.Medium
            color: btn.active ? "#ffffff"
                              : (btn.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.90))
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: btn.clicked()
    }
}
