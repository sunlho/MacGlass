import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import "components"

Item {
    id: islandRoot

    property bool expanded: false
    property string activeTab: settingsStore.islandLastTab || "music" // music | timer | calendar | weather | shelf
    readonly property bool isHubWideTab: activeTab === "weather" || activeTab === "calendar"
    property bool dragHovering: false
    property bool hovered: islandHover.hovered

    // 当前自动推导的灵动岛形态（优先级：drag > expanded > alert > hud > compact > idle）
    readonly property string mode: {
        if (dragHovering) return "drag"
        if (expanded) return "expanded"
        if (islandController.alertVisible) return "alert"
        if (islandController.hudVisible) return "hud"
        if (islandController.hasUnreadMsg || islandController.mediaPlaying || islandController.pomoActive) return "compact"
        return "idle"
    }

    readonly property bool alertMulti: islandController.alertVisible && islandController.alertBody.length > 22

    // 1:1 复刻原版 island.js islTarget(mode) 尺寸（宽、高、底部圆角）
    readonly property real targetW: {
        if (mode === "drag") return 400
        if (mode === "expanded") {
            if (isHubWideTab) {
                return Math.min(780, (parent ? parent.width : 1280) - 24)
            }
            return 460
        }
        if (mode === "alert") return alertMulti ? 400 : 380
        if (mode === "hud") return 320
        if (mode === "compact") return hovered ? 281 : 268
        return hovered ? 210 : 200
    }
    readonly property real targetH: {
        if (mode === "drag") return 108
        if (mode === "expanded") return isHubWideTab ? 470 : 214
        if (mode === "alert") return alertMulti ? 84 : 64
        if (mode === "hud") return 32
        if (mode === "compact") return hovered ? 26 : 24
        return hovered ? 26 : 24
    }
    readonly property real targetR: {
        if (mode === "expanded") return isHubWideTab ? 40 : 36
        if (mode === "drag") return 30
        if (mode === "alert") return alertMulti ? 26 : 24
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

    anchors.horizontalCenter: parent.horizontalCenter
    width: Math.min(820, parent ? parent.width : 820)
    height: 500

    function openWithSmartTab() {
        var saved = settingsStore.islandLastTab
        if (saved === "music" || saved === "timer" || saved === "calendar" || saved === "weather" || saved === "shelf") {
            activeTab = saved
        } else if (islandController.pomoActive && !islandController.mediaPlaying) {
            activeTab = "timer"
        } else if (islandController.hasMedia) {
            activeTab = "music"
        } else if (islandController.shelfItems.length > 0) {
            activeTab = "shelf"
        } else {
            activeTab = "timer"
        }
        expanded = true
        if (activeTab === "weather") {
            weatherPanel.ensureLoaded()
        } else if (activeTab === "calendar") {
            calendarPanel.ensureLoaded()
        }
        if (Window.window) {
            Window.window.requestActivate()
        }
    }

    function collapse() {
        expanded = false
        weatherService.clearSearchResults()
        calendarPanel.resetTransient()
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
                    islandController.activateCurrentAlert()
                } else if (islandRoot.mode === "compact" && islandController.hasUnreadMsg) {
                    islandController.openLatestUnread()
                } else {
                    islandRoot.openWithSmartTab()
                }
            }
        }

        // ---- 1. 紧凑态视图（未读消息常驻提醒 / 音乐封面+声波 / 番茄钟倒计时） ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            visible: islandRoot.mode === "compact"
            opacity: visible ? 1.0 : 0.0
            spacing: 8

            Behavior on opacity { NumberAnimation { duration: 160 } }

            // 1A. 左侧：未读消息应用小图标叠放（1:1 原版 .ic-msgstack，最多 3 个 16×16 图标）
            Row {
                visible: islandController.hasUnreadMsg
                spacing: -4
                Layout.alignment: Qt.AlignVCenter
                Repeater {
                    model: islandController.unreadApps
                    delegate: Rectangle {
                        width: 16
                        height: 16
                        radius: 4
                        color: "#000000"
                        border.width: 1
                        border.color: "#000000"
                        clip: true
                        z: 3 - index

                        Image {
                            visible: modelData.iconUrl && modelData.iconUrl.length > 0
                            anchors.fill: parent
                            anchors.margins: 1
                            source: modelData.iconUrl || ""
                            sourceSize.width: 48
                            sourceSize.height: 48
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            smooth: true
                            mipmap: true
                        }
                        Rectangle {
                            visible: !modelData.iconUrl || modelData.iconUrl.length === 0
                            anchors.centerIn: parent
                            width: 10; height: 10; radius: 5
                            color: modelData.accent || "#07C160"
                        }
                    }
                }
            }

            // 1B. 左侧：专辑封面或计时圆点（无未读消息时显示）
            Rectangle {
                visible: !islandController.hasUnreadMsg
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

            // 中间：仅在无未读消息时显示歌名/状态；有未读消息时左右分居（1:1 原版 .isl-compact justify-content: space-between）
            Item {
                visible: islandController.hasUnreadMsg
                Layout.fillWidth: true
            }

            Text {
                visible: !islandController.hasUnreadMsg
                Layout.fillWidth: true
                text: islandController.mediaPlaying
                      ? islandController.mediaTitle
                      : (islandController.pomoMode === "focus" ? "专注中" : "休息中")
                color: Qt.rgba(1, 1, 1, 0.90)
                font.pixelSize: 11
                elide: Text.ElideRight
                maximumLineCount: 1
            }

            // 2A. 右侧：未读消息应用名 + 红色未读圆点/数字徽章（1:1 原版 .ic-msgtxt）
            Row {
                visible: islandController.hasUnreadMsg
                spacing: 5
                Layout.alignment: Qt.AlignVCenter

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: islandController.latestUnreadLabel
                    color: "#FFFFFF"
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: islandController.unreadAppCount > 1 ? Math.max(14, unreadBadgeTxt.implicitWidth + 6) : 8
                    height: islandController.unreadAppCount > 1 ? 14 : 8
                    radius: height / 2
                    color: "#FF453A"
                    Text {
                        id: unreadBadgeTxt
                        visible: islandController.unreadAppCount > 1
                        anchors.centerIn: parent
                        text: String(islandController.unreadAppCount)
                        color: "#FFFFFF"
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }
            }

            // 2B. 右侧：音乐声波动画或倒计时数字（无未读消息时显示）
            Row {
                visible: !islandController.hasUnreadMsg && islandController.mediaPlaying && !islandController.pomoRunning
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
                            running: islandRoot.mode === "compact" && !islandController.hasUnreadMsg && islandController.mediaPlaying
                            loops: Animation.Infinite
                            NumberAnimation { to: 12 - (index % 2) * 3; duration: 240 + index * 70; easing.type: Easing.InOutSine }
                            NumberAnimation { to: 4 + (index % 2) * 2; duration: 240 + index * 60; easing.type: Easing.InOutSine }
                        }
                    }
                }
            }

            Text {
                visible: !islandController.hasUnreadMsg && islandController.pomoActive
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

        // ---- 3. 临时提示 / Windows 系统通知 / AI HTTP 通知视图（1:1 原版 .isl-alert） ----
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 13
            anchors.rightMargin: 18
            visible: islandRoot.mode === "alert"
            spacing: 11

            // 1:1 原版 .ia-icon.thumb.contain：40×40 圆角 11、#1C1C1E 深色底 + 0.5px 细边 + 4px 内留白
            Rectangle {
                readonly property bool isAppIcon: islandController.alertIconUrl.indexOf("image://appicon/") === 0
                width: 40
                height: 40
                radius: 11
                color: islandController.alertIconUrl.length > 0 ? "#1C1C1E" : islandController.alertAccent
                border.width: islandController.alertIconUrl.length > 0 ? 1 : 0
                border.color: Qt.rgba(1, 1, 1, 0.16)
                clip: true

                Image {
                    visible: islandController.alertIconUrl.length > 0
                    anchors.fill: parent
                    anchors.margins: parent.isAppIcon ? 4 : 0
                    source: islandController.alertIconUrl
                    sourceSize.width: 96
                    sourceSize.height: 96
                    fillMode: parent.isAppIcon ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                    asynchronous: true
                    smooth: true
                    mipmap: true
                }

                Rectangle {
                    visible: islandController.alertIconUrl.length === 0
                    anchors.centerIn: parent
                    width: 14
                    height: 14
                    radius: 7
                    color: Qt.rgba(1, 1, 1, 0.92)
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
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
                    color: Qt.rgba(1, 1, 1, 0.56)
                    font.pixelSize: 12
                    lineHeight: 1.38
                    wrapMode: islandRoot.alertMulti ? Text.WrapAtWordBoundaryOrAnywhere : Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: islandRoot.alertMulti ? 2 : 1
                }
            }

            // 1:1 原版 .ia-acc（右侧来源名标签，max-width 92px，rgba(255,255,255,0.42)）
            Text {
                visible: islandController.alertAppName.length > 0
                Layout.maximumWidth: 92
                text: islandController.alertAppName
                color: Qt.rgba(1, 1, 1, 0.42)
                font.pixelSize: 11
                elide: Text.ElideRight
                maximumLineCount: 1
                Layout.alignment: Qt.AlignVCenter
            }
        }

        // ---- 4. 拖文件暂存提示视图（1:1 原版 .isl-drag / .drag-zone / .drop-orb） ----
        Item {
            anchors.fill: parent
            anchors.topMargin: 12
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.bottomMargin: 14
            visible: islandRoot.mode === "drag"

            Rectangle {
                anchors.fill: parent
                radius: 20
                color: Qt.rgba(1, 1, 1, 0.04)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.28)

                Row {
                    anchors.centerIn: parent
                    spacing: 13

                    Rectangle {
                        width: 42
                        height: 42
                        radius: 21
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#5AC8FA" }
                            GradientStop { position: 0.75; color: "#0A84FF" }
                            GradientStop { position: 1.0; color: "#0066D6" }
                        }
                        Text {
                            anchors.centerIn: parent
                            text: "+"
                            color: "#FFFFFF"
                            font.pixelSize: 20
                            font.weight: Font.Medium
                        }
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text {
                            text: "松手即可暂存到文件架"
                            color: "#FFFFFF"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "支持任意文件与文件夹"
                            color: Qt.rgba(1, 1, 1, 0.50)
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }

        // ---- 5. 展开大面板（1:1 原版 .isl-home / .hub-top / .hub-tabs / .hub-card 统一尺寸与边距） ----
        ColumnLayout {
            anchors.fill: parent
            anchors.topMargin: 10
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.bottomMargin: 14
            visible: islandRoot.mode === "expanded"
            spacing: 10

            // 顶栏：macOS 分段标签栏 (.hub-tabs) + 收起按钮 (.hub-x)
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                spacing: 10

                // 统一底槽分段控件 (.hub-tabs)
                Rectangle {
                    height: 28
                    width: tabRow.implicitWidth + 4
                    radius: 10
                    color: Qt.rgba(1, 1, 1, 0.075)

                    Row {
                        id: tabRow
                        anchors.centerIn: parent
                        spacing: 2

                        Repeater {
                            model: [
                                { id: "music", label: "正在播放", badge: 0 },
                                { id: "timer", label: "专注计时", badge: 0 },
                                { id: "calendar", label: "日程", badge: 0 },
                                { id: "weather", label: "天气", badge: 0 },
                                { id: "shelf", label: "文件架", badge: islandController.shelfItems.length }
                            ]
                            delegate: Rectangle {
                                readonly property bool isActive: islandRoot.activeTab === modelData.id
                                height: 24
                                width: tabInner.implicitWidth + 20
                                radius: 8
                                color: isActive ? Qt.rgba(1, 1, 1, 0.17) : "transparent"

                                Behavior on color { ColorAnimation { duration: 150 } }

                                Row {
                                    id: tabInner
                                    anchors.centerIn: parent
                                    spacing: 5

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.label
                                        color: parent.parent.isActive
                                               ? "#FFFFFF"
                                               : (tabHover.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.58))
                                        font.pixelSize: 12
                                        font.weight: parent.parent.isActive ? Font.DemiBold : Font.Medium
                                    }

                                    Rectangle {
                                        visible: modelData.badge > 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: Math.max(15, badgeTxt.implicitWidth + 8)
                                        height: 15
                                        radius: 7.5
                                        color: "#0A84FF"
                                        Text {
                                            id: badgeTxt
                                            anchors.centerIn: parent
                                            text: String(modelData.badge)
                                            color: "#FFFFFF"
                                            font.pixelSize: 10
                                            font.weight: Font.Bold
                                        }
                                    }
                                }

                                MouseArea {
                                    id: tabHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        islandRoot.activeTab = modelData.id
                                        settingsStore.islandLastTab = modelData.id
                                        if (modelData.id === "weather") {
                                            weatherPanel.ensureLoaded()
                                        } else if (modelData.id === "calendar") {
                                            calendarPanel.ensureLoaded()
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // 右侧收起按钮 (#btn-collapse-island.hub-x)
                Rectangle {
                    width: 24
                    height: 24
                    radius: 12
                    color: closeIslMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(1, 1, 1, 0.10)
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: closeIslMouse.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.80)
                        font.pixelSize: 14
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

            // 展开态期间如果有日程/系统通知到达，顶部直接浮出提醒胶囊，不被展开态吞掉
            Rectangle {
                visible: islandController.alertVisible
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.11)
                border.width: 1
                border.color: islandController.alertAccent || "#0A84FF"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    Rectangle {
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: islandController.alertAccent || "#0A84FF"
                    }
                    Text {
                        text: islandController.alertTitle
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: islandController.alertBody
                        color: Qt.rgba(1, 1, 1, 0.72)
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Rectangle {
                        Layout.preferredWidth: 20
                        Layout.preferredHeight: 20
                        radius: 10
                        color: dismissBannerM.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "×"
                            color: Qt.rgba(1, 1, 1, 0.75)
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: dismissBannerM
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: islandController.dismissAlert()
                        }
                    }
                }
            }

            // 日程页签：1:1 原版双栏布局（左 372px 月历农历 + 右当日日程与新建编辑表单）
            CalendarPanel {
                id: calendarPanel
                visible: islandRoot.activeTab === "calendar"
                Layout.fillWidth: true
                Layout.fillHeight: true
            }

            // 天气页签：1:1 原版双栏布局（左实况渐变卡 + 右 24 小时与 7 日预报）
            WeatherPanel {
                id: weatherPanel
                visible: islandRoot.activeTab === "weather"
                Layout.fillWidth: true
                Layout.fillHeight: true
            }

            // 统一深色卡片内容区 (.hub-card)：切换任意页签外框高度与四周边距完全一致
            Rectangle {
                visible: !islandRoot.isHubWideTab
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 18
                bottomLeftRadius: 22
                bottomRightRadius: 22
                color: Qt.rgba(1, 1, 1, 0.065)
                clip: true

                // ---- Tab 1：正在播放（1:1 原版 .isl-music） ----
                ColumnLayout {
                    visible: islandRoot.activeTab === "music"
                    anchors.fill: parent
                    anchors.topMargin: 14
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.bottomMargin: 12
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 13

                        Rectangle {
                            width: 60
                            height: 60
                            radius: 14
                            clip: true
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: "#FA5C74" }
                                GradientStop { position: 1.0; color: "#B03AEA" }
                            }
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
                                color: "#FFFFFF"
                                font.pixelSize: 24
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                Layout.fillWidth: true
                                text: islandController.hasMedia ? "正在播放" : "媒体中心"
                                color: Qt.rgba(1, 1, 1, 0.40)
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                maximumLineCount: 1
                            }
                            Text {
                                Layout.fillWidth: true
                                text: islandController.hasMedia ? islandController.mediaTitle : "当前没有正在播放的媒体"
                                color: "#FFFFFF"
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                            Text {
                                Layout.fillWidth: true
                                text: islandController.hasMedia
                                      ? (islandController.mediaArtist.length > 0 ? islandController.mediaArtist : "媒体会话")
                                      : "打开网易云、QQ 音乐或浏览器播放即可同步"
                                color: Qt.rgba(1, 1, 1, 0.56)
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }
                        }

                        // 右侧 5 根动态声波条 (.im-top .isl-wave)
                        Row {
                            visible: islandController.hasMedia
                            spacing: 2.5
                            Layout.alignment: Qt.AlignVCenter
                            Repeater {
                                model: 5
                                delegate: Rectangle {
                                    width: 3
                                    height: islandController.mediaPlaying ? 10 : 5
                                    radius: 1.5
                                    color: "#FF6B8A"
                                    anchors.verticalCenter: parent.verticalCenter
                                    SequentialAnimation on height {
                                        running: islandRoot.mode === "expanded" && islandRoot.activeTab === "music" && islandController.mediaPlaying
                                        loops: Animation.Infinite
                                        NumberAnimation { to: 16 - (index % 2) * 4; duration: 240 + index * 65; easing.type: Easing.InOutSine }
                                        NumberAnimation { to: 5 + (index % 2) * 3; duration: 240 + index * 55; easing.type: Easing.InOutSine }
                                    }
                                }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // 底部播放控制栏 (.im-ctrls) — 纯矢量 SF 风格图标
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredHeight: 38
                        spacing: 30

                        // 上一首
                        Rectangle {
                            width: 38; height: 38; radius: 19
                            color: prevMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                            Shape {
                                anchors.centerIn: parent
                                width: 18; height: 14
                                antialiasing: true
                                ShapePath {
                                    fillColor: "#FFFFFF"; strokeWidth: 0
                                    startX: 9; startY: 2
                                    PathLine { x: 1; y: 7 }
                                    PathLine { x: 9; y: 12 }
                                    PathLine { x: 9; y: 2 }
                                }
                                ShapePath {
                                    fillColor: "#FFFFFF"; strokeWidth: 0
                                    startX: 17; startY: 2
                                    PathLine { x: 9; y: 7 }
                                    PathLine { x: 17; y: 12 }
                                    PathLine { x: 17; y: 2 }
                                }
                            }
                            MouseArea { id: prevMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: islandController.mediaPrev() }
                        }

                        // 播放 / 暂停
                        Rectangle {
                            width: 44; height: 44; radius: 22
                            color: playMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.08)
                            // 暂停：双竖条
                            Row {
                                visible: islandController.mediaPlaying
                                anchors.centerIn: parent
                                spacing: 4
                                Rectangle { width: 4.5; height: 16; radius: 1.5; color: "#FFFFFF" }
                                Rectangle { width: 4.5; height: 16; radius: 1.5; color: "#FFFFFF" }
                            }
                            // 播放：实心右三角
                            Shape {
                                visible: !islandController.mediaPlaying
                                anchors.centerIn: parent
                                anchors.horizontalCenterOffset: 1.5
                                width: 15; height: 17
                                antialiasing: true
                                ShapePath {
                                    fillColor: "#FFFFFF"; strokeWidth: 0
                                    startX: 1; startY: 1
                                    PathLine { x: 14; y: 8.5 }
                                    PathLine { x: 1; y: 16 }
                                    PathLine { x: 1; y: 1 }
                                }
                            }
                            MouseArea { id: playMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: islandController.mediaPlayPause() }
                        }

                        // 下一首
                        Rectangle {
                            width: 38; height: 38; radius: 19
                            color: nextMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                            Shape {
                                anchors.centerIn: parent
                                width: 18; height: 14
                                antialiasing: true
                                ShapePath {
                                    fillColor: "#FFFFFF"; strokeWidth: 0
                                    startX: 1; startY: 2
                                    PathLine { x: 9; y: 7 }
                                    PathLine { x: 1; y: 12 }
                                    PathLine { x: 1; y: 2 }
                                }
                                ShapePath {
                                    fillColor: "#FFFFFF"; strokeWidth: 0
                                    startX: 9; startY: 2
                                    PathLine { x: 17; y: 7 }
                                    PathLine { x: 9; y: 12 }
                                    PathLine { x: 9; y: 2 }
                                }
                            }
                            MouseArea { id: nextMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: islandController.mediaNext() }
                        }
                    }
                }

                // ---- Tab 2：专注计时（1:1 原版 .isl-timer + .hseg） ----
                ColumnLayout {
                    visible: islandRoot.activeTab === "timer"
                    anchors.fill: parent
                    anchors.topMargin: 14
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    anchors.bottomMargin: 14
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 12

                        // 左侧：圆形控制按钮 (.it-btns) + 分段模式切换 (.hseg)
                        ColumnLayout {
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 12

                            Row {
                                spacing: 10
                                // 主按钮：暂停/继续 (.it-btn.main) — 1:1 原版纯橙色矢量图标
                                Rectangle {
                                    width: 44; height: 44; radius: 22
                                    color: pomoToggleMouse.containsMouse
                                           ? Qt.rgba(255 / 255, 159 / 255, 10 / 255, 0.38)
                                           : Qt.rgba(255 / 255, 159 / 255, 10 / 255, 0.28)
                                    // 暂停：两根纯橙圆角竖条
                                    Row {
                                        visible: islandController.pomoRunning
                                        anchors.centerIn: parent
                                        spacing: 4
                                        Rectangle { width: 4.5; height: 15; radius: 1.5; color: "#FF9F0A" }
                                        Rectangle { width: 4.5; height: 15; radius: 1.5; color: "#FF9F0A" }
                                    }
                                    // 开始/继续：纯橙实心右三角
                                    Shape {
                                        visible: !islandController.pomoRunning
                                        anchors.centerIn: parent
                                        anchors.horizontalCenterOffset: 1.5
                                        width: 14; height: 16
                                        antialiasing: true
                                        ShapePath {
                                            fillColor: "#FF9F0A"; strokeWidth: 0
                                            startX: 1; startY: 1
                                            PathLine { x: 13; y: 8 }
                                            PathLine { x: 1; y: 15 }
                                            PathLine { x: 1; y: 1 }
                                        }
                                    }
                                    MouseArea {
                                        id: pomoToggleMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: islandController.togglePomo()
                                    }
                                }
                                // 次按钮：结束/重置 (.it-btn) — 1:1 原版纯白矢量 ×
                                Rectangle {
                                    width: 44; height: 44; radius: 22
                                    color: pomoResetMouse.containsMouse
                                           ? Qt.rgba(1, 1, 1, 0.26)
                                           : Qt.rgba(1, 1, 1, 0.16)
                                    Item {
                                        anchors.centerIn: parent
                                        width: 14; height: 14
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 15; height: 2.2; radius: 1.1; color: "#FFFFFF"
                                            rotation: 45; antialiasing: true
                                        }
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 15; height: 2.2; radius: 1.1; color: "#FFFFFF"
                                            rotation: -45; antialiasing: true
                                        }
                                    }
                                    MouseArea {
                                        id: pomoResetMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: islandController.resetPomo()
                                    }
                                }
                            }

                            // 1:1 原版 .hseg 分段模式切换
                            Rectangle {
                                height: 26
                                width: pomoSegRow.implicitWidth + 4
                                radius: 8
                                color: Qt.rgba(1, 1, 1, 0.08)

                                Row {
                                    id: pomoSegRow
                                    anchors.centerIn: parent
                                    spacing: 2

                                    Rectangle {
                                        height: 22; width: 64; radius: 6
                                        color: islandController.pomoMode === "focus" ? Qt.rgba(1, 1, 1, 0.18) : "transparent"
                                        Text {
                                            anchors.centerIn: parent
                                            text: "专注 25m"
                                            color: islandController.pomoMode === "focus" ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.58)
                                            font.pixelSize: 11
                                            font.weight: islandController.pomoMode === "focus" ? Font.DemiBold : Font.Normal
                                        }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: islandController.setPomoPreset(25, "focus") }
                                    }
                                    Rectangle {
                                        height: 22; width: 60; radius: 6
                                        color: islandController.pomoMode === "break" ? Qt.rgba(1, 1, 1, 0.18) : "transparent"
                                        Text {
                                            anchors.centerIn: parent
                                            text: "短休 5m"
                                            color: islandController.pomoMode === "break" ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.58)
                                            font.pixelSize: 11
                                            font.weight: islandController.pomoMode === "break" ? Font.DemiBold : Font.Normal
                                        }
                                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: islandController.setPomoPreset(5, "break") }
                                    }
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        // 右侧：橙色标题 + 大号等宽数字 (.it-right / .it-time)
                        ColumnLayout {
                            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                            spacing: 2

                            Text {
                                Layout.alignment: Qt.AlignRight
                                text: islandController.pomoMode === "focus" ? "专注计时" : "短休计时"
                                color: islandController.pomoMode === "focus" ? "#FF9F0A" : "#30D158"
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            Text {
                                Layout.alignment: Qt.AlignRight
                                text: islandController.pomoText
                                color: islandController.pomoMode === "focus" ? "#FF9F0A" : "#30D158"
                                opacity: islandController.pomoRunning ? 1.0 : 0.60
                                font.pixelSize: 44
                                font.weight: Font.Medium
                                font.family: "Consolas"
                            }
                        }
                    }

                    // 底部细进度条
                    Rectangle {
                        Layout.fillWidth: true
                        height: 4
                        radius: 2
                        color: Qt.rgba(1, 1, 1, 0.14)
                        Rectangle {
                            width: parent.width * islandController.pomoProgress
                            height: parent.height
                            radius: 2
                            color: islandController.pomoMode === "focus" ? "#FF9F0A" : "#30D158"
                        }
                    }
                }

                // ---- Tab 3：文件暂存架（1:1 原版 .home-shelf / .hs-zone / .shelf-item） ----
                ColumnLayout {
                    visible: islandRoot.activeTab === "shelf"
                    anchors.fill: parent
                    anchors.topMargin: 10
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.bottomMargin: 10
                    spacing: 8

                    // 空态：原版虚线投放区 (.hs-zone)
                    Rectangle {
                        visible: islandController.shelfItems.length === 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 14
                        color: Qt.rgba(1, 1, 1, 0.02)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.20)

                        Column {
                            anchors.centerIn: parent
                            spacing: 8

                            Rectangle {
                                width: 38; height: 38; radius: 19
                                anchors.horizontalCenter: parent.horizontalCenter
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: "#5AC8FA" }
                                    GradientStop { position: 0.75; color: "#0A84FF" }
                                    GradientStop { position: 1.0; color: "#0066D6" }
                                }
                                Text { anchors.centerIn: parent; text: "+"; color: "#FFFFFF"; font.pixelSize: 19; font.weight: Font.Medium }
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "把文件拖到顶部灵动岛暂存"
                                color: Qt.rgba(1, 1, 1, 0.90)
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "左键打开 · 右键在资源管理器中定位"
                                color: Qt.rgba(1, 1, 1, 0.45)
                                font.pixelSize: 11
                            }
                        }
                    }

                    // 有文件时：标题栏 + 紧凑列表 (.shelf-item)
                    RowLayout {
                        visible: islandController.shelfItems.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        Layout.rightMargin: 2

                        Text {
                            text: "文件暂存架"
                            color: "#FFFFFF"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: islandController.shelfItems.length + " 项"
                            color: Qt.rgba(1, 1, 1, 0.45)
                            font.pixelSize: 11
                        }
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            height: 22
                            width: 44
                            radius: 7
                            color: clearShelfMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.10)
                            Text { anchors.centerIn: parent; text: "清空"; color: Qt.rgba(1, 1, 1, 0.85); font.pixelSize: 11 }
                            MouseArea {
                                id: clearShelfMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: islandController.clearShelf()
                            }
                        }
                    }

                    ListView {
                        visible: islandController.shelfItems.length > 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        model: islandController.shelfItems
                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 26
                            radius: 7
                            color: shelfRowMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.10) : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 4
                                spacing: 7

                                Image {
                                    width: 16; height: 16
                                    source: modelData.iconUrl
                                    sourceSize.width: 48; sourceSize.height: 48
                                    asynchronous: true; smooth: true; mipmap: true
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    color: Qt.rgba(1, 1, 1, 0.92)
                                    font.pixelSize: 12
                                    elide: Text.ElideMiddle
                                    maximumLineCount: 1
                                }
                                Rectangle {
                                    width: 18; height: 18; radius: 9
                                    color: delItemMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : "transparent"
                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        color: delItemMouse.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.45)
                                        font.pixelSize: 12
                                    }
                                    MouseArea {
                                        id: delItemMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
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
}
