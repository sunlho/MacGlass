import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes

Item {
    id: islandRoot

    property bool expanded: false
    property string activeTab: "music" // music | timer | shelf
    property bool dragHovering: false
    property bool hovered: islandHover.hovered

    // 当前自动推导的灵动岛形态（优先级：drag > expanded > alert > hud > compact > idle）
    readonly property string mode: {
        if (dragHovering) return "drag"
        if (expanded) return "expanded"
        if (islandController.alertVisible) return "alert"
        if (islandController.hudVisible) return "hud"
        if (islandController.mediaPlaying || islandController.pomoActive) return "compact"
        return "idle"
    }

    // 1:1 复刻原版 island.js islTarget(mode) 尺寸（宽、高、底部圆角）
    readonly property real targetW: {
        if (mode === "drag") return 400
        if (mode === "expanded") return 440
        if (mode === "alert") return 380
        if (mode === "hud") return 320
        if (mode === "compact") return hovered ? 281 : 268
        return hovered ? 210 : 200
    }
    readonly property real targetH: {
        if (mode === "drag") return 108
        if (mode === "expanded") return activeTab === "shelf" ? 236 : 196
        if (mode === "alert") return 64
        if (mode === "hud") return 32
        if (mode === "compact") return hovered ? 26 : 24
        return hovered ? 26 : 24
    }
    readonly property real targetR: {
        if (mode === "expanded") return 36
        if (mode === "drag") return 30
        if (mode === "alert") return 24
        if (mode === "hud") return 16
        if (mode === "compact") return hovered ? 13 : 11
        return hovered ? 12 : 10
    }

    // 暴露给 MenuBarWindow 的交互包围盒
    readonly property real boxX: capsule.x - 9
    readonly property real boxY: capsule.y
    readonly property real boxW: capsule.width + 18
    readonly property real boxH: capsule.height
    readonly property bool isInteractiveOpen: expanded || dragHovering

    anchors.top: parent.top
    anchors.horizontalCenter: parent.horizontalCenter
    width: 480
    height: 260

    function openWithSmartTab() {
        if (islandController.pomoActive && !islandController.mediaPlaying) {
            activeTab = "timer"
        } else if (islandController.hasMedia) {
            activeTab = "music"
        } else if (islandController.shelfItems.length > 0) {
            activeTab = "shelf"
        } else {
            activeTab = "timer"
        }
        expanded = true
    }

    function collapse() {
        expanded = false
    }

    // ---- 1:1 原版贴顶刘海左右 9x9 内凹外翻圆角耳朵 (#island-anchor::before / ::after) ----
    Shape {
        x: capsule.x - 9
        y: 0
        width: 9
        height: 9
        antialiasing: true
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "#000000"
            strokeWidth: 0
            strokeColor: "transparent"
            startX: 0; startY: 0
            PathLine { x: 9; y: 0 }
            PathLine { x: 9; y: 9 }
            PathArc {
                x: 0; y: 0
                radiusX: 9; radiusY: 9
                direction: PathArc.Counterclockwise
            }
        }
    }

    Shape {
        x: capsule.x + capsule.width
        y: 0
        width: 9
        height: 9
        antialiasing: true
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "#000000"
            strokeWidth: 0
            strokeColor: "transparent"
            startX: 0; startY: 0
            PathLine { x: 9; y: 0 }
            PathArc {
                x: 0; y: 9
                radiusX: 9; radiusY: 9
                direction: PathArc.Counterclockwise
            }
            PathLine { x: 0; y: 0 }
        }
    }

    // ---- 1:1 原版纯黑贴顶刘海主体 (#island: top=0, 顶部直角, 仅底部两个圆角) ----
    Rectangle {
        id: capsule
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: islandRoot.targetW
        height: islandRoot.targetH
        topLeftRadius: 0
        topRightRadius: 0
        bottomLeftRadius: islandRoot.targetR
        bottomRightRadius: islandRoot.targetR
        color: "#000000"
        clip: true

        Behavior on width {
            NumberAnimation { duration: 420; easing.type: Easing.OutBack; easing.overshoot: 0.65 }
        }
        Behavior on height {
            NumberAnimation { duration: 420; easing.type: Easing.OutBack; easing.overshoot: 0.65 }
        }
        Behavior on bottomLeftRadius {
            NumberAnimation { duration: 360; easing.type: Easing.OutCubic }
        }
        Behavior on bottomRightRadius {
            NumberAnimation { duration: 360; easing.type: Easing.OutCubic }
        }

        HoverHandler {
            id: islandHover
            blocking: false
        }

        // 文件拖拽暂存接收区
        DropArea {
            anchors.fill: parent
            anchors.margins: -12
            onEntered: function(drag) {
                if (drag.hasUrls) {
                    drag.accept(Qt.CopyAction)
                    islandRoot.dragHovering = true
                }
            }
            onExited: islandRoot.dragHovering = false
            onDropped: function(drop) {
                islandRoot.dragHovering = false
                if (!drop.hasUrls) return
                for (var i = 0; i < drop.urls.length; ++i) {
                    islandController.addShelfPath(String(drop.urls[i]))
                }
            }
        }

        // 非展开态点击行为
        MouseArea {
            anchors.fill: parent
            visible: !islandRoot.expanded
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (islandRoot.mode === "alert") {
                    islandController.dismissAlert()
                } else {
                    islandRoot.openWithSmartTab()
                }
            }
        }

        // ---- 1. 紧凑态视图（音乐封面+声波 / 番茄钟倒计时） ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            visible: islandRoot.mode === "compact"
            opacity: visible ? 1.0 : 0.0
            spacing: 8

            Behavior on opacity { NumberAnimation { duration: 160 } }

            // 左侧：专辑封面或计时圆点
            Rectangle {
                width: 16
                height: 16
                radius: islandController.mediaPlaying ? 4 : 8
                color: islandController.mediaPlaying ? "#2C2C2E" : "#FF9F0A"
                clip: true

                Image {
                    visible: islandController.mediaPlaying && islandController.mediaArtUrl.length > 0
                    anchors.fill: parent
                    source: islandController.mediaArtUrl
                    fillMode: Image.PreserveAspectCrop
                    smooth: true
                }
            }

            Text {
                Layout.fillWidth: true
                text: islandController.mediaPlaying
                      ? islandController.mediaTitle
                      : (islandController.pomoMode === "focus" ? "专注中" : "休息中")
                color: Qt.rgba(1, 1, 1, 0.90)
                font.pixelSize: 11
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            // 右侧：音乐声波动画或倒计时数字
            Row {
                visible: islandController.mediaPlaying && !islandController.pomoRunning
                spacing: 2
                Layout.alignment: Qt.AlignVCenter
                Repeater {
                    model: 4
                    delegate: Rectangle {
                        id: barWave
                        width: 2.5
                        height: 6
                        radius: 1.2
                        color: "#30D158"
                        anchors.verticalCenter: parent.verticalCenter
                        SequentialAnimation on height {
                            running: islandRoot.mode === "compact" && islandController.mediaPlaying
                            loops: Animation.Infinite
                            NumberAnimation { to: 12 - (index % 2) * 3; duration: 240 + index * 70; easing.type: Easing.InOutSine }
                            NumberAnimation { to: 4 + (index % 2) * 2; duration: 240 + index * 60; easing.type: Easing.InOutSine }
                        }
                    }
                }
            }

            Text {
                visible: islandController.pomoActive
                text: islandController.pomoText
                color: "#FF9F0A"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.family: "Consolas"
            }
        }

        // ---- 2. 音量 HUD 视图 ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            visible: islandRoot.mode === "hud"
            spacing: 10

            Text {
                text: islandController.hudMuted ? "🔇" : "🔊"
                font.pixelSize: 13
            }

            Text {
                text: islandController.hudLabel
                color: Qt.rgba(1, 1, 1, 0.85)
                font.pixelSize: 12
            }

            Rectangle {
                Layout.fillWidth: true
                height: 6
                radius: 3
                color: Qt.rgba(1, 1, 1, 0.20)

                Rectangle {
                    width: parent.width * (islandController.hudValue / 100.0)
                    height: parent.height
                    radius: 3
                    color: islandController.hudMuted ? "#FF453A" : "#FFFFFF"
                    Behavior on width { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }
                }
            }

            Text {
                text: islandController.hudValue + "%"
                color: Qt.rgba(1, 1, 1, 0.90)
                font.pixelSize: 12
                font.weight: Font.Medium
                Layout.preferredWidth: 32
                horizontalAlignment: Text.AlignRight
            }
        }

        // ---- 3. 临时提示 / AI HTTP 通知视图 ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            visible: islandRoot.mode === "alert"
            spacing: 12

            Rectangle {
                width: 10
                height: 10
                radius: 5
                color: islandController.alertAccent
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    Layout.fillWidth: true
                    text: islandController.alertTitle
                    color: "#FFFFFF"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
                Text {
                    Layout.fillWidth: true
                    text: islandController.alertBody
                    color: Qt.rgba(1, 1, 1, 0.72)
                    font.pixelSize: 11
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
        }

        // ---- 4. 拖文件暂存提示视图 ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            visible: islandRoot.mode === "drag"
            spacing: 12

            Rectangle {
                width: 28
                height: 28
                radius: 14
                color: "#0A84FF"
                Text {
                    anchors.centerIn: parent
                    text: "+"
                    color: "#FFFFFF"
                    font.pixelSize: 18
                    font.weight: Font.Bold
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "松手即可暂存到文件架"
                    color: "#FFFFFF"
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Text {
                    text: "支持任意文件与文件夹"
                    color: Qt.rgba(1, 1, 1, 0.58)
                    font.pixelSize: 11
                }
            }
        }

        // ---- 5. 展开大面板（正在播放 / 专注计时 / 文件暂存架） ----
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            visible: islandRoot.mode === "expanded"
            spacing: 10

            // 顶部 Tab 栏 + 收起按钮
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: [
                        { id: "music", label: "正在播放" },
                        { id: "timer", label: "专注计时" },
                        { id: "shelf", label: "文件架 (" + islandController.shelfItems.length + ")" }
                    ]
                    delegate: Rectangle {
                        height: 24
                        width: tabLbl.implicitWidth + 18
                        radius: 12
                        color: islandRoot.activeTab === modelData.id
                               ? Qt.rgba(1, 1, 1, 0.22)
                               : Qt.rgba(1, 1, 1, 0.07)
                        Text {
                            id: tabLbl
                            anchors.centerIn: parent
                            text: modelData.label
                            color: islandRoot.activeTab === modelData.id ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.65)
                            font.pixelSize: 11
                            font.weight: islandRoot.activeTab === modelData.id ? Font.DemiBold : Font.Normal
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: islandRoot.activeTab = modelData.id
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    width: 22
                    height: 22
                    radius: 11
                    color: closeIslMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.10)
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#FFFFFF"
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: closeIslMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: islandRoot.collapse()
                    }
                }
            }

            // Tab 1：正在播放
            ColumnLayout {
                visible: islandRoot.activeTab === "music"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        width: 52
                        height: 52
                        radius: 10
                        color: Qt.rgba(1, 1, 1, 0.10)
                        clip: true
                        Image {
                            visible: islandController.mediaArtUrl.length > 0
                            anchors.fill: parent
                            source: islandController.mediaArtUrl
                            fillMode: Image.PreserveAspectCrop
                            smooth: true
                        }
                        Text {
                            visible: islandController.mediaArtUrl.length === 0
                            anchors.centerIn: parent
                            text: "♪"
                            color: Qt.rgba(1, 1, 1, 0.55)
                            font.pixelSize: 22
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Text {
                            Layout.fillWidth: true
                            text: islandController.hasMedia ? islandController.mediaTitle : "当前没有正在播放的媒体"
                            color: "#FFFFFF"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                        Text {
                            Layout.fillWidth: true
                            text: islandController.hasMedia
                                  ? (islandController.mediaArtist.length > 0 ? islandController.mediaArtist : "媒体会话")
                                  : "打开网易云、QQ 音乐或浏览器播放即可同步"
                            color: Qt.rgba(1, 1, 1, 0.60)
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                    }
                }

                // 播放控制按钮
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 22

                    Rectangle {
                        width: 34; height: 34; radius: 17
                        color: prevMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.16) : "transparent"
                        Text { anchors.centerIn: parent; text: "⏮"; color: "#FFFFFF"; font.pixelSize: 16 }
                        MouseArea { id: prevMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: islandController.mediaPrev() }
                    }

                    Rectangle {
                        width: 40; height: 40; radius: 20
                        color: playMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.28) : Qt.rgba(1, 1, 1, 0.18)
                        Text { anchors.centerIn: parent; text: islandController.mediaPlaying ? "⏸" : "▶"; color: "#FFFFFF"; font.pixelSize: 16 }
                        MouseArea { id: playMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: islandController.mediaPlayPause() }
                    }

                    Rectangle {
                        width: 34; height: 34; radius: 17
                        color: nextMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.16) : "transparent"
                        Text { anchors.centerIn: parent; text: "⏭"; color: "#FFFFFF"; font.pixelSize: 16 }
                        MouseArea { id: nextMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: islandController.mediaNext() }
                    }
                }
            }

            // Tab 2：专注番茄钟
            ColumnLayout {
                visible: islandRoot.activeTab === "timer"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Text {
                        text: islandController.pomoText
                        color: "#FF9F0A"
                        font.pixelSize: 34
                        font.weight: Font.DemiBold
                        font.family: "Consolas"
                    }

                    Item { Layout.fillWidth: true }

                    ColumnLayout {
                        spacing: 6
                        Row {
                            spacing: 6
                            Rectangle {
                                width: 58; height: 26; radius: 13
                                color: islandController.pomoMode === "focus" ? "#FF9F0A" : Qt.rgba(1, 1, 1, 0.12)
                                Text { anchors.centerIn: parent; text: "专注 25m"; color: "#FFFFFF"; font.pixelSize: 11 }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: islandController.setPomoPreset(25, "focus") }
                            }
                            Rectangle {
                                width: 54; height: 26; radius: 13
                                color: islandController.pomoMode === "break" ? "#30D158" : Qt.rgba(1, 1, 1, 0.12)
                                Text { anchors.centerIn: parent; text: "休息 5m"; color: "#FFFFFF"; font.pixelSize: 11 }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: islandController.setPomoPreset(5, "break") }
                            }
                        }

                        Row {
                            spacing: 6
                            Rectangle {
                                width: 58; height: 28; radius: 14
                                color: islandController.pomoRunning ? "#FF453A" : "#30D158"
                                Text { anchors.centerIn: parent; text: islandController.pomoRunning ? "暂停" : "开始"; color: "#FFFFFF"; font.pixelSize: 12; font.weight: Font.DemiBold }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: islandController.togglePomo() }
                            }
                            Rectangle {
                                width: 54; height: 28; radius: 14
                                color: Qt.rgba(1, 1, 1, 0.14)
                                Text { anchors.centerIn: parent; text: "重置"; color: "#FFFFFF"; font.pixelSize: 12 }
                                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: islandController.resetPomo() }
                            }
                        }
                    }
                }

                // 进度条
                Rectangle {
                    Layout.fillWidth: true
                    height: 5
                    radius: 2.5
                    color: Qt.rgba(1, 1, 1, 0.15)
                    Rectangle {
                        width: parent.width * islandController.pomoProgress
                        height: parent.height
                        radius: 2.5
                        color: islandController.pomoMode === "focus" ? "#FF9F0A" : "#30D158"
                    }
                }
            }

            // Tab 3：文件暂存架
            ColumnLayout {
                visible: islandRoot.activeTab === "shelf"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 6

                Text {
                    visible: islandController.shelfItems.length === 0
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 28
                    text: "把任意文件拖到顶部灵动岛即可暂存"
                    color: Qt.rgba(1, 1, 1, 0.48)
                    font.pixelSize: 12
                }

                ListView {
                    visible: islandController.shelfItems.length > 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    model: islandController.shelfItems
                    delegate: Rectangle {
                        width: ListView.view.width
                        height: 30
                        radius: 8
                        color: shelfRowMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(1, 1, 1, 0.06)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 8

                            Image {
                                width: 18; height: 18
                                source: modelData.iconUrl
                                sourceSize.width: 48; sourceSize.height: 48
                                asynchronous: true; smooth: true; mipmap: true
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.name
                                color: "#FFFFFF"
                                font.pixelSize: 12
                                elide: Text.ElideMiddle
                                maximumLineCount: 1
                            }
                            Text {
                                text: "×"
                                color: Qt.rgba(1, 1, 1, 0.55)
                                font.pixelSize: 13
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: islandController.removeShelfIndex(index)
                                }
                            }
                        }

                        MouseArea {
                            id: shelfRowMouse
                            anchors.fill: parent
                            anchors.rightMargin: 24
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.LeftButton) {
                                    islandController.openShelfItem(modelData.path)
                                } else if (mouse.button === Qt.RightButton) {
                                    islandController.revealShelfItem(modelData.path)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
