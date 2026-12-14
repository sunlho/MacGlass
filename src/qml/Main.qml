import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: root
    width: 480
    height: 44
    x: Math.round((Screen.width - width) / 2)
    y: 12
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    title: "MacGlass Qt Shell"

    property string activationHint: ""

    Component.onCompleted: {
        win32Window.applyShellOverlayStyle(root, launchEnableBlur)
        win32Bridge.refreshWindows()
    }

    Connections {
        target: singleInstance
        function onSecondInstanceActivated(args) {
            root.show()
            root.raise()
            root.activationHint = "检测到重复启动，已激活当前实例"
            hintClearTimer.restart()
        }
    }

    Timer {
        id: hintClearTimer
        interval: 3000
        onTriggered: root.activationHint = ""
    }

    Rectangle {
        anchors.fill: parent
        radius: 14
        color: Qt.rgba(0.11, 0.11, 0.13, 0.62)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.22)

        DragHandler {
            onActiveChanged: {
                if (active) {
                    root.startSystemMove()
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 10
            spacing: 10

            Rectangle {
                width: 8
                height: 8
                radius: 4
                color: win32Bridge.running ? "#30D158" : "#FF9F0A"
            }

            Text {
                text: "MacGlass Qt6"
                color: "#FFFFFF"
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            Text {
                Layout.fillWidth: true
                text: root.activationHint.length > 0 ? root.activationHint : win32Bridge.lastStatus
                color: root.activationHint.length > 0 ? "#64D2FF" : Qt.rgba(1, 1, 1, 0.78)
                font.pixelSize: 12
                elide: Text.ElideRight
            }

            Button {
                text: "刷新"
                implicitHeight: 26
                onClicked: win32Bridge.refreshWindows()
                contentItem: Text {
                    text: parent.text
                    color: "#FFFFFF"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 8
                    color: parent.hovered ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.12)
                }
            }

            Button {
                text: "退出"
                implicitHeight: 26
                onClicked: Qt.quit()
                contentItem: Text {
                    text: parent.text
                    color: "#FFFFFF"
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 8
                    color: parent.hovered ? Qt.rgba(1, 0.27, 0.23, 0.72) : Qt.rgba(1, 0.27, 0.23, 0.45)
                }
            }
        }
    }
}
