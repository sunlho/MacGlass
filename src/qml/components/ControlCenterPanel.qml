import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: ccRoot

    property bool isDark: settingsStore.themeMode !== "light"
    property real vibX: 0
    property real vibY: 0
    property real vibW: Screen.width
    property real vibH: Screen.height

    // "" | "display" | "sound" | "wifi" | "bt"
    property string activeDetail: ""
    property string joiningSsid: ""

    signal closeRequested()

    width: 336
    readonly property real maxPanelHeight: Math.max(320, Screen.height - 48)
    implicitHeight: activeDetail.length > 0
                    ? Math.max(220, Math.min(maxPanelHeight, detailCard.implicitHeight + 24))
                    : Math.min(maxPanelHeight, mainCol.implicitHeight + 24)
    height: implicitHeight

    Behavior on height {
        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
    }

    function openPanel() {
        activeDetail = ""
        joiningSsid = ""
        controlCenter.refreshOnOpen()
    }

    function openDetail(name) {
        activeDetail = name
        joiningSsid = ""
        if (name === "sound") {
            controlCenter.loadAudioDevices()
        } else if (name === "wifi") {
            controlCenter.loadWifiList(false)
        } else if (name === "bt") {
            controlCenter.loadBluetoothDevices()
        }
    }

    function closeDetail() {
        activeDetail = ""
        joiningSsid = ""
    }

    // ---- 主题色板（1:1 复刻原版 control-center.html） ----
    readonly property color accentBlue: isDark ? "#0A84FF" : "#007AFF"
    readonly property color accentGreen: isDark ? "#30D158" : "#28CD41"
    readonly property color modBg: isDark ? Qt.rgba(1, 1, 1, 0.085) : Qt.rgba(1, 1, 1, 0.62)
    readonly property color modHover: isDark ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(1, 1, 1, 0.82)
    readonly property color modBorder: isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.06)
    readonly property color circleBg: isDark ? Qt.rgba(1, 1, 1, 0.15) : Qt.rgba(0, 0, 0, 0.08)
    readonly property string circleGlyphHex: isDark ? "f2f2f7" : "3a3a3c"
    readonly property color trackBg: isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
    readonly property color fillBg: isDark ? "#F5F5F7" : "#FFFFFF"
    readonly property string fillGlyphHex: isDark ? "48484a" : "48484a"
    readonly property color labelColor: isDark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.86)
    readonly property color subColor: isDark ? Qt.rgba(0.92, 0.92, 0.96, 0.58) : Qt.rgba(0.24, 0.24, 0.26, 0.62)
    readonly property color sepColor: isDark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08)
    readonly property string labelHex: isDark ? "f2f2f7" : "1c1c1e"
    readonly property string subHex: isDark ? "a0a0ab" : "6e6e73"

    // ---- 复用子组件：圆形图标徽章 ----
    component CcCircle: Rectangle {
        property string iconName: ""
        property bool active: false
        property color activeColor: ccRoot.accentBlue
        property int circleSize: 30
        property int glyphSize: 16

        width: circleSize
        height: circleSize
        radius: circleSize / 2
        color: active ? activeColor : ccRoot.circleBg

        Behavior on color { ColorAnimation { duration: 160 } }

        Image {
            anchors.centerIn: parent
            width: parent.glyphSize
            height: parent.glyphSize
            source: parent.iconName.length > 0
                    ? ("image://ccicon/" + parent.iconName + "/" + (parent.active ? "ffffff" : ccRoot.circleGlyphHex))
                    : ""
            sourceSize.width: parent.glyphSize * 2
            sourceSize.height: parent.glyphSize * 2
            smooth: true
        }
    }

    // ---- 复用子组件：macOS 粗胶囊滑块 ----
    component CcSlider: Item {
        id: slRoot
        property int value: 50
        property int minValue: 0
        property int maxValue: 100
        property int trackHeight: 24
        property string glyphName: "sun"
        property bool enabledControl: true
        property bool glyphClickable: false

        signal valueEdited(int newValue)
        signal glyphClicked()

        implicitHeight: trackHeight
        opacity: enabledControl ? 1.0 : 0.45

        readonly property real ratio: Math.max(0, Math.min(1, (value - minValue) / Math.max(1, maxValue - minValue)))

        Rectangle {
            id: trackRect
            anchors.fill: parent
            radius: trackHeight / 2
            color: ccRoot.trackBg
            border.width: 1
            border.color: ccRoot.modBorder

            // 白色填充条
            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: slRoot.trackHeight + (parent.width - slRoot.trackHeight) * slRoot.ratio
                radius: slRoot.trackHeight / 2
                color: ccRoot.fillBg
            }

            // 圆形滑块头
            Rectangle {
                y: 0
                x: (parent.width - slRoot.trackHeight) * slRoot.ratio
                width: slRoot.trackHeight
                height: slRoot.trackHeight
                radius: slRoot.trackHeight / 2
                color: "#FFFFFF"
                border.width: 1
                border.color: Qt.rgba(0, 0, 0, 0.12)
            }

            // 左侧图标（音量图标可点击静音）
            Item {
                id: glyphBox
                x: 0
                y: 0
                width: slRoot.trackHeight
                height: slRoot.trackHeight
                z: 3

                Image {
                    anchors.centerIn: parent
                    width: slRoot.trackHeight - 10
                    height: slRoot.trackHeight - 10
                    source: "image://ccicon/" + slRoot.glyphName + "/" + ccRoot.fillGlyphHex
                    sourceSize.width: 32
                    sourceSize.height: 32
                    smooth: true
                }

                MouseArea {
                    anchors.fill: parent
                    enabled: slRoot.enabledControl && slRoot.glyphClickable
                    onClicked: slRoot.glyphClicked()
                }
            }

            MouseArea {
                anchors.fill: parent
                enabled: slRoot.enabledControl
                z: 2
                preventStealing: true

                function updateFromX(mx) {
                    var usable = Math.max(1, width - slRoot.trackHeight)
                    var t = Math.max(0, Math.min(1, (mx - slRoot.trackHeight / 2) / usable))
                    var v = Math.round(slRoot.minValue + t * (slRoot.maxValue - slRoot.minValue))
                    slRoot.valueEdited(v)
                }

                onPressed: function(mouse) {
                    if (slRoot.glyphClickable && mouse.x <= slRoot.trackHeight) {
                        slRoot.glyphClicked()
                        return
                    }
                    updateFromX(mouse.x)
                }
                onPositionChanged: function(mouse) {
                    if (pressed) {
                        updateFromX(mouse.x)
                    }
                }
            }
        }
    }

    // ---- 复用子组件：macOS 拨动开关 ----
    component CcSwitch: Rectangle {
        property bool checked: false
        signal toggled()

        width: 34
        height: 20
        radius: 10
        color: checked ? ccRoot.accentBlue : ccRoot.trackBg
        Behavior on color { ColorAnimation { duration: 160 } }

        Rectangle {
            width: 16
            height: 16
            radius: 8
            y: 2
            x: parent.checked ? 16 : 2
            color: "#FFFFFF"
            Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: parent.toggled()
        }
    }

    // ---- 复用子组件：快捷开关磁贴（2×1） ----
    component CcTile: Rectangle {
        id: tileItem
        property string iconName: ""
        property string title: ""
        property string subtitle: ""
        property bool active: false

        signal clicked()

        radius: 16
        color: tileMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
        border.width: 1
        border.color: ccRoot.modBorder
        scale: tileMouse.pressed ? 0.965 : 1.0
        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 9

            CcCircle {
                iconName: tileItem.iconName
                active: tileItem.active
                circleSize: 30
                glyphSize: 15
            }

            Column {
                Layout.fillWidth: true
                spacing: 1

                Text {
                    width: parent.width
                    text: tileItem.title
                    color: ccRoot.labelColor
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    visible: tileItem.subtitle.length > 0
                    width: parent.width
                    text: tileItem.subtitle
                    color: ccRoot.subColor
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }
        }

        MouseArea {
            id: tileMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: tileItem.clicked()
        }
    }

    // ---- 复用子组件：详情页底部跳转行 ----
    component CcRowBtn: Rectangle {
        property string text: ""
        signal clicked()

        Layout.fillWidth: true
        implicitHeight: 30
        radius: 8
        color: rbMouse.containsMouse ? ccRoot.modHover : "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6

            Text {
                Layout.fillWidth: true
                text: parent.parent.text
                color: ccRoot.labelColor
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Image {
                width: 12
                height: 12
                source: "image://ccicon/chev/" + ccRoot.subHex
                sourceSize.width: 24
                sourceSize.height: 24
                smooth: true
            }
        }

        MouseArea {
            id: rbMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: parent.clicked()
        }
    }

    // ---- 液态玻璃底板 ----
    GlassSurface {
        anchors.fill: parent
        variant: "panel"
        isDark: ccRoot.isDark
        vibX: ccRoot.vibX
        vibY: ccRoot.vibY
        vibW: ccRoot.vibW
        vibH: ccRoot.vibH
        radius: 26
    }

    // =========================================================================
    // 主视图（小屏/高缩放下自动可滚动，不截断底栏）
    // =========================================================================
    Flickable {
        id: mainScroll
        anchors.fill: parent
        anchors.margins: 12
        contentWidth: width
        contentHeight: mainCol.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        opacity: ccRoot.activeDetail.length > 0 ? 0.0 : 1.0
        scale: ccRoot.activeDetail.length > 0 ? 0.94 : 1.0
        enabled: ccRoot.activeDetail.length === 0

        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        Column {
            id: mainCol
            width: mainScroll.width
            spacing: 8

        // ---- 1. 顶部 Hero（左 2×2 网络模块 + 右 2 个药丸模块） ----
        RowLayout {
            width: parent.width
            spacing: 8

            // 左侧：Wi-Fi / 蓝牙
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 128
                radius: 18
                topLeftRadius: 14
                color: ccRoot.modBg
                border.width: 1
                border.color: ccRoot.modBorder

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    anchors.topMargin: 12
                    anchors.bottomMargin: 12
                    spacing: 8

                    // Wi-Fi 行
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        RowLayout {
                            anchors.fill: parent
                            spacing: 9
                            CcCircle {
                                iconName: "wifi"
                                active: controlCenter.hasWifi && controlCenter.wifiOn
                                circleSize: 32
                                glyphSize: 16
                            }
                            Column {
                                Layout.fillWidth: true
                                Text {
                                    width: parent.width
                                    text: "Wi-Fi"
                                    color: ccRoot.labelColor
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: !controlCenter.hasWifi ? "无无线网卡"
                                          : (controlCenter.wifiOn ? (controlCenter.wifiName.length > 0 ? controlCenter.wifiName : "未连接") : "关")
                                    color: ccRoot.subColor
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: ccRoot.openDetail("wifi")
                        }
                    }

                    // 蓝牙 行
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        RowLayout {
                            anchors.fill: parent
                            spacing: 9
                            CcCircle {
                                iconName: "bluetooth"
                                active: controlCenter.hasBluetooth && controlCenter.bluetoothOn
                                circleSize: 32
                                glyphSize: 16
                            }
                            Column {
                                Layout.fillWidth: true
                                Text {
                                    width: parent.width
                                    text: "蓝牙"
                                    color: ccRoot.labelColor
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: !controlCenter.hasBluetooth ? "无蓝牙"
                                          : (controlCenter.bluetoothOn ? "开" : "关")
                                    color: ccRoot.subColor
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: ccRoot.openDetail("bt")
                        }
                    }
                }
            }

            // 右侧两枚药丸：专注模式 + 深色模式
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 128
                spacing: 8

                // 专注模式（勿扰）
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 18
                    topRightRadius: 14
                    color: focusMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
                    border.width: 1
                    border.color: ccRoot.modBorder
                    scale: focusMouse.pressed ? 0.965 : 1.0
                    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 9

                        CcCircle {
                            iconName: "moon"
                            active: settingsStore.doNotDisturb
                            activeColor: "#5E5CE6"
                            circleSize: 32
                            glyphSize: 16
                        }
                        Column {
                            Layout.fillWidth: true
                            Text {
                                width: parent.width
                                text: "专注模式"
                                color: ccRoot.labelColor
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: settingsStore.doNotDisturb ? "勿扰模式" : "关闭"
                                color: ccRoot.subColor
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                    }

                    MouseArea {
                        id: focusMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: settingsStore.doNotDisturb = !settingsStore.doNotDisturb
                    }
                }

                // 深色模式
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 18
                    color: themeMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
                    border.width: 1
                    border.color: ccRoot.modBorder
                    scale: themeMouse.pressed ? 0.965 : 1.0
                    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 9

                        CcCircle {
                            iconName: "appearance"
                            active: ccRoot.isDark
                            circleSize: 32
                            glyphSize: 16
                        }
                        Column {
                            Layout.fillWidth: true
                            Text {
                                width: parent.width
                                text: "深色模式"
                                color: ccRoot.labelColor
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: settingsStore.themeMode === "auto" ? "自动" : (ccRoot.isDark ? "开" : "关")
                                color: ccRoot.subColor
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                    }

                    MouseArea {
                        id: themeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: settingsStore.themeMode = ccRoot.isDark ? "light" : "dark"
                    }
                }
            }
        }

        // ---- 2. 显示器亮度滑块 ----
        Rectangle {
            width: parent.width
            height: 60
            radius: 18
            color: ccRoot.modBg
            border.width: 1
            border.color: ccRoot.modBorder

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 11
                anchors.rightMargin: 11
                anchors.topMargin: 8
                anchors.bottomMargin: 9
                spacing: 6

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 16

                    RowLayout {
                        anchors.fill: parent
                        Text {
                            Layout.fillWidth: true
                            text: "显示器"
                            color: ccRoot.labelColor
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: controlCenter.brightnessSupported ? (controlCenter.brightness + "%") : "不支持"
                            color: ccRoot.subColor
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: ccRoot.openDetail("display")
                    }
                }

                CcSlider {
                    Layout.fillWidth: true
                    value: controlCenter.brightness
                    minValue: 5
                    maxValue: 100
                    glyphName: "sun"
                    enabledControl: controlCenter.brightnessSupported
                    onValueEdited: function(v) { controlCenter.setBrightness(v) }
                }
            }
        }

        // ---- 3. 声音音量滑块 ----
        Rectangle {
            width: parent.width
            height: 60
            radius: 18
            color: ccRoot.modBg
            border.width: 1
            border.color: ccRoot.modBorder

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 11
                anchors.rightMargin: 11
                anchors.topMargin: 8
                anchors.bottomMargin: 9
                spacing: 6

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 16

                    RowLayout {
                        anchors.fill: parent
                        Text {
                            Layout.fillWidth: true
                            text: "声音"
                            color: ccRoot.labelColor
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: controlCenter.muted ? "静音" : (controlCenter.volume + "%")
                            color: ccRoot.subColor
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: ccRoot.openDetail("sound")
                    }
                }

                CcSlider {
                    Layout.fillWidth: true
                    value: controlCenter.muted ? 0 : controlCenter.volume
                    minValue: 0
                    maxValue: 100
                    glyphName: (controlCenter.muted || controlCenter.volume === 0)
                               ? "mute"
                               : (controlCenter.volume < 45 ? "speakerLow" : "speaker")
                    glyphClickable: true
                    onGlyphClicked: controlCenter.toggleMute()
                    onValueEdited: function(v) { controlCenter.setVolume(v) }
                }
            }
        }

        // ---- 4. 快捷开关 2×2 网格 ----
        GridLayout {
            width: parent.width
            columns: 2
            columnSpacing: 8
            rowSpacing: 8

            CcTile {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                iconName: "taskbar"
                title: "隐藏任务栏"
                subtitle: settingsStore.hideWindowsTaskbar ? "已隐藏" : "已显示"
                active: settingsStore.hideWindowsTaskbar
                onClicked: settingsStore.hideWindowsTaskbar = !settingsStore.hideWindowsTaskbar
            }

            CcTile {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                iconName: "dock"
                title: "Dock 避让"
                subtitle: settingsStore.dockAutoHide ? "自动隐藏" : "常驻"
                active: settingsStore.dockAutoHide
                onClicked: settingsStore.dockAutoHide = !settingsStore.dockAutoHide
            }

            CcTile {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                iconName: "power"
                title: "开机自启"
                subtitle: settingsStore.autoStart ? "已开启" : "关闭"
                active: settingsStore.autoStart
                onClicked: settingsStore.autoStart = !settingsStore.autoStart
            }

            CcTile {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                iconName: "screenshot"
                title: "截屏"
                subtitle: "区域截图"
                active: false
                onClicked: {
                    ccRoot.closeRequested()
                    controlCenter.triggerScreenshot()
                }
            }
        }

        // ---- 7. 底栏：锁屏 / 睡眠 / 设置 / 退出还原 ----
        RowLayout {
            width: parent.width
            spacing: 6

            // 锁屏
            Rectangle {
                width: 28
                height: 28
                radius: 14
                color: lockMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
                border.width: 1
                border.color: ccRoot.modBorder
                Image {
                    anchors.centerIn: parent
                    width: 13
                    height: 13
                    source: "image://ccicon/lock/" + ccRoot.labelHex
                    sourceSize.width: 26
                    sourceSize.height: 26
                    smooth: true
                }
                MouseArea {
                    id: lockMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        ccRoot.closeRequested()
                        menuBarController.lockScreen()
                    }
                }
            }

            // 睡眠
            Rectangle {
                width: 28
                height: 28
                radius: 14
                color: sleepMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
                border.width: 1
                border.color: ccRoot.modBorder
                Image {
                    anchors.centerIn: parent
                    width: 13
                    height: 13
                    source: "image://ccicon/sleep/" + ccRoot.labelHex
                    sourceSize.width: 26
                    sourceSize.height: 26
                    smooth: true
                }
                MouseArea {
                    id: sleepMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        ccRoot.closeRequested()
                        menuBarController.sleepSystem()
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // 设置…
            Rectangle {
                height: 28
                implicitWidth: setRow.implicitWidth + 20
                radius: 14
                color: setMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
                border.width: 1
                border.color: ccRoot.modBorder

                Row {
                    id: setRow
                    anchors.centerIn: parent
                    spacing: 5
                    Image {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 13
                        height: 13
                        source: "image://ccicon/gear/" + ccRoot.labelHex
                        sourceSize.width: 26
                        sourceSize.height: 26
                        smooth: true
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "设置…"
                        color: ccRoot.labelColor
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: setMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        ccRoot.closeRequested()
                        settingsStore.openSettings("appearance")
                    }
                }
            }

            // 退出还原
            Rectangle {
                height: 28
                implicitWidth: quitLbl.implicitWidth + 20
                radius: 14
                color: quitMouse.containsMouse ? ccRoot.modHover : ccRoot.modBg
                border.width: 1
                border.color: ccRoot.modBorder

                Text {
                    id: quitLbl
                    anchors.centerIn: parent
                    text: "退出还原"
                    color: ccRoot.isDark ? "#FF6961" : "#E5362C"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: quitMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        ccRoot.closeRequested()
                        menuBarController.requestAppQuit()
                    }
                }
            }
        }
        }
    }

    // =========================================================================
    // 详情子面板（显示器 / 声音 / Wi-Fi / 蓝牙）
    // =========================================================================
    Item {
        id: detailLayer
        anchors.fill: parent
        anchors.margins: 12
        opacity: ccRoot.activeDetail.length > 0 ? 1.0 : 0.0
        scale: ccRoot.activeDetail.length > 0 ? 1.0 : 0.92
        visible: opacity > 0.01
        enabled: ccRoot.activeDetail.length > 0

        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

        Rectangle {
            id: detailCard
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            implicitHeight: detailCol.implicitHeight + 26
            height: Math.min(parent.height, implicitHeight)
            radius: 14
            color: ccRoot.modBg
            border.width: 1
            border.color: ccRoot.modBorder
            clip: true

            ColumnLayout {
                id: detailCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 13
                spacing: 10

                // ---- 顶部标题栏（返回按钮 + 圆形图标 + 标题 + 可选开关） ----
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle {
                        width: 24
                        height: 24
                        radius: 12
                        color: backMouse.containsMouse ? ccRoot.modHover : ccRoot.circleBg

                        Image {
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            source: "image://ccicon/back/" + ccRoot.labelHex
                            sourceSize.width: 24
                            sourceSize.height: 24
                            smooth: true
                        }
                        MouseArea {
                            id: backMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: ccRoot.closeDetail()
                        }
                    }

                    CcCircle {
                        circleSize: 28
                        glyphSize: 15
                        active: ccRoot.activeDetail === "wifi" ? controlCenter.wifiOn
                                : (ccRoot.activeDetail === "bt" ? controlCenter.bluetoothOn : true)
                        iconName: ccRoot.activeDetail === "display" ? "sun"
                                  : (ccRoot.activeDetail === "sound" ? "speaker"
                                  : (ccRoot.activeDetail === "wifi" ? "wifi" : "bluetooth"))
                    }

                    Text {
                        Layout.fillWidth: true
                        text: ccRoot.activeDetail === "display" ? "显示器"
                              : (ccRoot.activeDetail === "sound" ? "声音"
                              : (ccRoot.activeDetail === "wifi" ? "Wi-Fi" : "蓝牙"))
                        color: ccRoot.labelColor
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }

                    CcSwitch {
                        visible: ccRoot.activeDetail === "wifi" && controlCenter.hasWifi
                        checked: controlCenter.wifiOn
                        onToggled: controlCenter.toggleWifiRadio()
                    }
                }

                // =============================================================
                // 详情 A：显示器
                // =============================================================
                ColumnLayout {
                    visible: ccRoot.activeDetail === "display"
                    Layout.fillWidth: true
                    spacing: 10

                    CcSlider {
                        Layout.fillWidth: true
                        trackHeight: 28
                        value: controlCenter.brightness
                        minValue: 5
                        maxValue: 100
                        glyphName: "sun"
                        enabledControl: controlCenter.brightnessSupported
                        onValueEdited: function(v) { controlCenter.setBrightness(v) }
                    }

                    Text {
                        visible: !controlCenter.brightnessSupported
                        Layout.fillWidth: true
                        text: "这台显示器不支持调节亮度（外接显示器需开启 DDC/CI）"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        text: "外观"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: [
                                { id: "light", label: "浅色" },
                                { id: "dark", label: "深色" },
                                { id: "auto", label: "自动" }
                            ]
                            delegate: ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 44
                                    radius: 10
                                    clip: true
                                    border.width: 2
                                    border.color: settingsStore.themeMode === modelData.id ? ccRoot.accentBlue : ccRoot.modBorder
                                    color: modelData.id === "light" ? "#FFFFFF" : "#1C1C1E"

                                    // 浅色顶条 / 深色顶条 / 自动左右拼色
                                    Rectangle {
                                        visible: modelData.id !== "auto"
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        height: 11
                                        color: modelData.id === "light" ? "#F5F5F7" : "#3A3A3E"
                                    }
                                    Rectangle {
                                        visible: modelData.id === "auto"
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        width: parent.width / 2
                                        color: "#F5F5F7"
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: settingsStore.themeMode = modelData.id
                                    }
                                }

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: modelData.label
                                    color: ccRoot.labelColor
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: ccRoot.sepColor }

                    CcRowBtn {
                        text: "夜间模式…"
                        onClicked: {
                            ccRoot.closeRequested()
                            controlCenter.openUri("ms-settings:nightlight")
                        }
                    }
                    CcRowBtn {
                        text: "显示器设置…"
                        onClicked: {
                            ccRoot.closeRequested()
                            controlCenter.openUri("ms-settings:display")
                        }
                    }
                }

                // =============================================================
                // 详情 B：声音
                // =============================================================
                ColumnLayout {
                    visible: ccRoot.activeDetail === "sound"
                    Layout.fillWidth: true
                    spacing: 10

                    CcSlider {
                        Layout.fillWidth: true
                        trackHeight: 28
                        value: controlCenter.muted ? 0 : controlCenter.volume
                        minValue: 0
                        maxValue: 100
                        glyphName: (controlCenter.muted || controlCenter.volume === 0)
                                   ? "mute"
                                   : (controlCenter.volume < 45 ? "speakerLow" : "speaker")
                        glyphClickable: true
                        onGlyphClicked: controlCenter.toggleMute()
                        onValueEdited: function(v) { controlCenter.setVolume(v) }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: ccRoot.sepColor }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: "静音"
                            color: ccRoot.labelColor
                            font.pixelSize: 12
                        }
                        CcSwitch {
                            checked: controlCenter.muted
                            onToggled: controlCenter.toggleMute()
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: ccRoot.sepColor }

                    Text {
                        text: "输出"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }

                    Text {
                        visible: controlCenter.audioLoading && controlCenter.audioDevices.length === 0
                        text: "正在读取输出设备…"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                    }

                    Flickable {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(180, audioListCol.implicitHeight)
                        contentHeight: audioListCol.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: audioListCol
                            width: parent.width
                            spacing: 2

                            Repeater {
                                model: controlCenter.audioDevices
                                delegate: Rectangle {
                                    width: audioListCol.width
                                    height: 34
                                    radius: 8
                                    color: adMouse.containsMouse ? ccRoot.modHover : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        anchors.rightMargin: 6
                                        spacing: 9

                                        CcCircle {
                                            circleSize: 26
                                            glyphSize: 14
                                            iconName: modelData.kind || "speaker"
                                            active: Boolean(modelData.isDefault)
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.name || ""
                                            color: ccRoot.labelColor
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }

                                    MouseArea {
                                        id: adMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: controlCenter.setDefaultAudioDevice(modelData.id)
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: ccRoot.sepColor }

                    CcRowBtn {
                        text: "声音设置…"
                        onClicked: {
                            ccRoot.closeRequested()
                            controlCenter.openUri("ms-settings:sound")
                        }
                    }
                }

                // =============================================================
                // 详情 C：Wi-Fi
                // =============================================================
                ColumnLayout {
                    visible: ccRoot.activeDetail === "wifi"
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        visible: !controlCenter.hasWifi
                        text: "未检测到无线网卡"
                        color: ccRoot.subColor
                        font.pixelSize: 12
                    }

                    Text {
                        visible: controlCenter.hasWifi && !controlCenter.wifiOn
                        text: "Wi-Fi 已关闭"
                        color: ccRoot.subColor
                        font.pixelSize: 12
                    }

                    Text {
                        visible: controlCenter.hasWifi && controlCenter.wifiOn && controlCenter.wifiLoading
                                 && controlCenter.wifiKnown.length === 0 && controlCenter.wifiOther.length === 0
                        text: "正在扫描附近网络…"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                    }

                    Flickable {
                        visible: controlCenter.hasWifi && controlCenter.wifiOn
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(280, wifiScrollCol.implicitHeight)
                        contentHeight: wifiScrollCol.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: wifiScrollCol
                            width: parent.width
                            spacing: 4

                            // 已知网络
                            Text {
                                visible: controlCenter.wifiKnown.length > 0
                                text: "已知网络"
                                color: ccRoot.subColor
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }

                            Repeater {
                                model: controlCenter.wifiKnown
                                delegate: Rectangle {
                                    width: wifiScrollCol.width
                                    height: 34
                                    radius: 8
                                    color: wkMouse.containsMouse ? ccRoot.modHover : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        anchors.rightMargin: 6
                                        spacing: 8

                                        CcCircle {
                                            circleSize: 26
                                            glyphSize: 14
                                            iconName: modelData.signalIcon || "wifi"
                                            active: Boolean(modelData.connected)
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.ssid || ""
                                            color: ccRoot.labelColor
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            visible: modelData.connected || controlCenter.wifiBusySsid === modelData.ssid
                                            text: controlCenter.wifiBusySsid === modelData.ssid ? "连接中…" : "已连接"
                                            color: ccRoot.subColor
                                            font.pixelSize: 11
                                        }
                                        Image {
                                            visible: Boolean(modelData.secure)
                                            width: 12
                                            height: 12
                                            source: "image://ccicon/lockSm/" + ccRoot.subHex
                                            sourceSize.width: 24
                                            sourceSize.height: 24
                                            smooth: true
                                        }
                                    }

                                    MouseArea {
                                        id: wkMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            if (modelData.connected) {
                                                controlCenter.disconnectWifi()
                                            } else {
                                                controlCenter.connectWifiProfile(modelData.profile || "", modelData.ssid || "")
                                            }
                                        }
                                    }
                                }
                            }

                            // 其他网络
                            Text {
                                visible: controlCenter.wifiOther.length > 0
                                topPadding: 4
                                text: "其他网络"
                                color: ccRoot.subColor
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }

                            Repeater {
                                model: controlCenter.wifiOther
                                delegate: Column {
                                    width: wifiScrollCol.width
                                    spacing: 4

                                    Rectangle {
                                        width: parent.width
                                        height: 34
                                        radius: 8
                                        color: woMouse.containsMouse ? ccRoot.modHover : "transparent"

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 4
                                            anchors.rightMargin: 6
                                            spacing: 8

                                            CcCircle {
                                                circleSize: 26
                                                glyphSize: 14
                                                iconName: modelData.signalIcon || "wifi"
                                                active: false
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData.ssid || ""
                                                color: ccRoot.labelColor
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                            }
                                            Image {
                                                visible: Boolean(modelData.secure)
                                                width: 12
                                                height: 12
                                                source: "image://ccicon/lockSm/" + ccRoot.subHex
                                                sourceSize.width: 24
                                                sourceSize.height: 24
                                                smooth: true
                                            }
                                        }

                                        MouseArea {
                                            id: woMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: {
                                                if (!modelData.secure) {
                                                    controlCenter.joinWifi(modelData.ssid || "", "")
                                                } else {
                                                    ccRoot.joiningSsid = (ccRoot.joiningSsid === modelData.ssid) ? "" : modelData.ssid
                                                }
                                            }
                                        }
                                    }

                                    // 内联密码输入框
                                    RowLayout {
                                        visible: ccRoot.joiningSsid === modelData.ssid
                                        width: parent.width - 36
                                        x: 34
                                        spacing: 6

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 26
                                            radius: 7
                                            color: ccRoot.trackBg
                                            border.width: 1
                                            border.color: pwdInput.activeFocus ? ccRoot.accentBlue : ccRoot.modBorder

                                            TextInput {
                                                id: pwdInput
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                verticalAlignment: TextInput.AlignVCenter
                                                echoMode: TextInput.Password
                                                color: ccRoot.labelColor
                                                font.pixelSize: 12
                                                clip: true
                                                onAccepted: controlCenter.joinWifi(modelData.ssid || "", text)

                                                Text {
                                                    anchors.fill: parent
                                                    verticalAlignment: TextInput.AlignVCenter
                                                    text: "输入 Wi-Fi 密码"
                                                    color: ccRoot.subColor
                                                    font.pixelSize: 11
                                                    visible: !pwdInput.text && !pwdInput.activeFocus
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredHeight: 26
                                            Layout.preferredWidth: 46
                                            radius: 7
                                            color: ccRoot.accentBlue

                                            Text {
                                                anchors.centerIn: parent
                                                text: "加入"
                                                color: "#FFFFFF"
                                                font.pixelSize: 12
                                                font.weight: Font.DemiBold
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                onClicked: controlCenter.joinWifi(modelData.ssid || "", pwdInput.text)
                                            }
                                        }
                                    }
                                }
                            }

                            Text {
                                visible: controlCenter.wifiJoinError.length > 0
                                leftPadding: 34
                                text: controlCenter.wifiJoinError
                                color: "#FF6961"
                                font.pixelSize: 11
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: ccRoot.sepColor }

                    CcRowBtn {
                        text: "Wi-Fi 设置…"
                        onClicked: {
                            ccRoot.closeRequested()
                            controlCenter.openUri("ms-settings:network-wifi")
                        }
                    }
                }

                // =============================================================
                // 详情 D：蓝牙
                // =============================================================
                ColumnLayout {
                    visible: ccRoot.activeDetail === "bt"
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        text: "设备"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }

                    Text {
                        visible: controlCenter.btLoading && controlCenter.btDevices.length === 0
                        text: "正在读取已配对设备…"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                    }

                    Text {
                        visible: !controlCenter.btLoading && controlCenter.btDevices.length === 0
                        text: "暂无已配对蓝牙设备"
                        color: ccRoot.subColor
                        font.pixelSize: 11
                    }

                    Flickable {
                        visible: controlCenter.btDevices.length > 0
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(220, btListCol.implicitHeight)
                        contentHeight: btListCol.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: btListCol
                            width: parent.width
                            spacing: 2

                            Repeater {
                                model: controlCenter.btDevices
                                delegate: Rectangle {
                                    width: btListCol.width
                                    height: 34
                                    radius: 8
                                    color: btMouse.containsMouse ? ccRoot.modHover : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        anchors.rightMargin: 6
                                        spacing: 9

                                        CcCircle {
                                            circleSize: 26
                                            glyphSize: 14
                                            iconName: modelData.kind || "bluetooth"
                                            active: Boolean(modelData.connected)
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.name || ""
                                            color: ccRoot.labelColor
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            text: modelData.connected ? "已连接" : "未连接"
                                            color: ccRoot.subColor
                                            font.pixelSize: 11
                                        }
                                    }

                                    MouseArea {
                                        id: btMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            ccRoot.closeRequested()
                                            controlCenter.openUri("ms-settings:bluetooth")
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: ccRoot.sepColor }

                    CcRowBtn {
                        text: "蓝牙设置…"
                        onClicked: {
                            ccRoot.closeRequested()
                            controlCenter.openUri("ms-settings:bluetooth")
                        }
                    }
                }
            }
        }
    }
}
