import QtQuick

// 液态玻璃内嵌卡片组件（对应原版 .liquid-card）
Item {
    id: card

    property bool isDark: settingsStore.themeMode !== "light"
    property bool isTahoe: settingsStore.glassStyle !== "classic"
    property real radius: 14
    property bool interactive: false
    property bool hovered: false
    property bool active: false

    default property alias contentData: contentHolder.data

    Rectangle {
        anchors.fill: parent
        radius: card.radius
        antialiasing: true
        color: {
            if (card.active) {
                return Qt.rgba(10 / 255, 132 / 255, 255 / 255, card.isDark ? 0.28 : 0.16)
            }
            if (card.isDark) {
                if (card.interactive && card.hovered) return Qt.rgba(1, 1, 1, card.isTahoe ? 0.15 : 0.12)
                return Qt.rgba(1, 1, 1, card.isTahoe ? 0.08 : 0.065)
            }
            if (card.interactive && card.hovered) return Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.09)
            return Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.05)
        }
        border.width: 1
        border.color: {
            if (card.active) {
                return Qt.rgba(10 / 255, 132 / 255, 255 / 255, 0.55)
            }
            if (card.isDark) {
                return Qt.rgba(1, 1, 1, (card.interactive && card.hovered) ? 0.24 : (card.isTahoe ? 0.16 : 0.10))
            }
            return Qt.rgba(15 / 255, 23 / 255, 42 / 255, (card.interactive && card.hovered) ? 0.14 : 0.08)
        }

        Behavior on color { ColorAnimation { duration: 150 } }
        Behavior on border.color { ColorAnimation { duration: 150 } }

        // 顶部 1px 玻璃高光
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Math.max(6, card.radius * 0.5)
            anchors.rightMargin: Math.max(6, card.radius * 0.5)
            anchors.topMargin: 1
            height: 1
            color: card.isDark ? Qt.rgba(1, 1, 1, card.isTahoe ? 0.20 : 0.10)
                               : Qt.rgba(1, 1, 1, 0.72)
        }
    }

    Item {
        id: contentHolder
        anchors.fill: parent
    }
}
