import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

Window {
    id: win

    readonly property bool isDark: settingsStore.themeMode !== "light"
    readonly property bool isTahoe: settingsStore.glassStyle !== "classic"
    // 1:1 复刻原版 renderer/settings.html 实底圆角窗口（零 DWM 毛玻璃卡顿，Win10/Win11 圆角完全一致）
    readonly property real windowRadius: 14
    property string currentPage: "appearance"

    width: 760
    height: 540
    minimumWidth: 680
    minimumHeight: 480
    visible: false
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: "MacGlass 设置"

    function openPage(page) {
        if (page && page.length > 0) {
            currentPage = page
        }
        if (!visible) {
            x = Math.round((Screen.width - width) / 2)
            y = Math.round((Screen.height - height) / 2)
            show()
        } else if (visibility === Window.Minimized) {
            showNormal()
        }
        raise()
        requestActivate()
    }

    Connections {
        target: settingsStore
        function onOpenSettingsRequested(page) {
            win.openPage(page)
        }
    }

    // ---- 复用内置 macOS 风格开关 ----
    component MacSwitch: Item {
        id: sw
        property bool checked: false
        signal toggled(bool value)

        implicitWidth: 42
        implicitHeight: 24

        Rectangle {
            anchors.fill: parent
            radius: 12
            color: sw.checked
                   ? "#34C759"
                   : (win.isDark ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(0, 0, 0, 0.16))
            border.width: 1
            border.color: sw.checked
                          ? Qt.rgba(1, 1, 1, 0.22)
                          : (win.isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.08))
            Behavior on color { ColorAnimation { duration: 150 } }

            Rectangle {
                width: 20
                height: 20
                radius: 10
                y: 2
                x: sw.checked ? (parent.width - width - 2) : 2
                color: "#FFFFFF"
                border.width: 0.5
                border.color: Qt.rgba(0, 0, 0, 0.14)
                Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: sw.toggled(!sw.checked)
        }
    }

    // ---- 复用内置 macOS 风格滑块行 ----
    component MacSliderRow: Item {
        id: srow
        property string title: ""
        property string subtitle: ""
        property string valueText: ""
        property real from: 0
        property real to: 1
        property real stepSize: 0.05
        property real value: 0.5
        property bool enabledControl: true
        signal valueEdited(real newVal)

        implicitHeight: subtitle.length > 0 ? 74 : 58
        Layout.fillWidth: true
        opacity: enabledControl ? 1.0 : 0.45

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 10
            anchors.bottomMargin: 10
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: srow.title
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.92)
                    }
                    Text {
                        visible: srow.subtitle.length > 0
                        text: srow.subtitle
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 11
                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
                    }
                }
                Text {
                    text: srow.valueText
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: "#0A84FF"
                }
            }

            Slider {
                id: sliderCtrl
                Layout.fillWidth: true
                implicitHeight: 20
                enabled: srow.enabledControl
                from: srow.from
                to: srow.to
                stepSize: srow.stepSize
                value: srow.value
                onMoved: srow.valueEdited(value)

                background: Rectangle {
                    x: sliderCtrl.leftPadding
                    y: sliderCtrl.topPadding + sliderCtrl.availableHeight / 2 - height / 2
                    width: sliderCtrl.availableWidth
                    height: 4
                    radius: 2
                    color: win.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.12)

                    Rectangle {
                        width: sliderCtrl.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: "#0A84FF"
                    }
                }

                handle: Rectangle {
                    x: sliderCtrl.leftPadding + sliderCtrl.visualPosition * (sliderCtrl.availableWidth - width)
                    y: sliderCtrl.topPadding + sliderCtrl.availableHeight / 2 - height / 2
                    width: 16
                    height: 16
                    radius: 8
                    color: "#FFFFFF"
                    border.width: 1
                    border.color: sliderCtrl.pressed ? "#0A84FF" : Qt.rgba(0, 0, 0, 0.22)
                }
            }
        }
    }

    // ---- 复用设置开关行 ----
    component ToggleRow: Item {
        id: trow
        property string title: ""
        property string subtitle: ""
        property bool checked: false
        signal toggled(bool value)

        implicitHeight: subtitle.length > 0 ? 58 : 46
        Layout.fillWidth: true

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: trow.title
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: win.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.92)
                }
                Text {
                    visible: trow.subtitle.length > 0
                    text: trow.subtitle
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 11
                    color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }

            MacSwitch {
                checked: trow.checked
                onToggled: function(v) { trow.toggled(v) }
            }
        }
    }

    // ---- 卡片内分隔线 ----
    component RowDivider: Rectangle {
        Layout.fillWidth: true
        Layout.leftMargin: 14
        Layout.rightMargin: 14
        height: 1
        color: win.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.08)
    }

    // ---- 左侧分类导航项 ----
    component NavItem: Item {
        id: nav
        property string pageId: ""
        property string label: ""
        property string badgeGlyph: ""
        property color badgeColor: "#0A84FF"
        readonly property bool selected: win.currentPage === pageId

        Layout.fillWidth: true
        implicitHeight: 36

        Rectangle {
            anchors.fill: parent
            radius: 9
            color: nav.selected
                   ? "#0A84FF"
                   : (navMouse.containsMouse
                      ? (win.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.06))
                      : "transparent")
            Behavior on color { ColorAnimation { duration: 120 } }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 10

                Rectangle {
                    width: 22
                    height: 22
                    radius: 6
                    color: nav.selected ? Qt.rgba(1, 1, 1, 0.24) : nav.badgeColor

                    Text {
                        anchors.centerIn: parent
                        text: nav.badgeGlyph
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        color: "#FFFFFF"
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: nav.label
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 13
                    font.weight: nav.selected ? Font.DemiBold : Font.Normal
                    color: nav.selected
                           ? "#FFFFFF"
                           : (win.isDark ? Qt.rgba(1, 1, 1, 0.90) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.88))
                }
            }
        }

        MouseArea {
            id: navMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: win.currentPage = nav.pageId
        }
    }

    // ---- 主窗口液态玻璃容器 ----
    Item {
        id: frameRoot
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: win.hide()

        // 1:1 复刻原版 renderer/settings.html 主窗口底色与描边
        Rectangle {
            anchors.fill: parent
            radius: win.windowRadius
            color: win.isDark ? "#1E1E20" : "#F5F5F7"
            border.width: 1
            border.color: win.isDark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.16)
            antialiasing: true
        }

        // 顶部可拖动标题栏区域
        Item {
            id: titleDragBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 46
            z: 2

            MouseArea {
                anchors.fill: parent
                onPressed: win.startSystemMove()
            }
        }

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // ---- 左侧栏（1:1 复刻原版 --sb-bg） ----
            Rectangle {
                Layout.preferredWidth: 206
                Layout.fillHeight: true
                color: win.isDark ? "#2A2A2D" : "#E8E8EC"
                radius: win.windowRadius

                // 补齐右侧两个直角，只保留左侧上下大圆角
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: win.windowRadius
                    color: parent.color
                }

                // 1px 分割线
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    color: win.isDark ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(0, 0, 0, 0.09)
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 6

                    // macOS 红黄绿交通灯
                    Row {
                        Layout.leftMargin: 4
                        Layout.topMargin: 2
                        Layout.bottomMargin: 12
                        spacing: 8
                        z: 5

                        Rectangle {
                            width: 12; height: 12; radius: 6
                            color: closeBtnMouse.containsMouse ? "#FF3B30" : "#FF5F57"
                            border.width: 0.5; border.color: Qt.rgba(0, 0, 0, 0.22)
                            MouseArea {
                                id: closeBtnMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.hide()
                            }
                        }
                        Rectangle {
                            width: 12; height: 12; radius: 6
                            color: minBtnMouse.containsMouse ? "#F5A623" : "#FEBC2E"
                            border.width: 0.5; border.color: Qt.rgba(0, 0, 0, 0.22)
                            MouseArea {
                                id: minBtnMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.showMinimized()
                            }
                        }
                        Rectangle {
                            width: 12; height: 12; radius: 6
                            color: "#28C840"
                            opacity: 0.45
                            border.width: 0.5; border.color: Qt.rgba(0, 0, 0, 0.22)
                        }
                    }

                    // 品牌抬头
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        Layout.bottomMargin: 10
                        spacing: 10

                        Image {
                            source: "image://appicon/builtin/settings"
                            sourceSize.width: 64
                            sourceSize.height: 64
                            width: 32
                            height: 32
                            smooth: true
                            mipmap: true
                        }

                        ColumnLayout {
                            spacing: 1
                            Text {
                                text: "MacGlass"
                                font.family: "Microsoft YaHei UI"
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: win.isDark ? "#FFFFFF" : "#0F172A"
                            }
                            Text {
                                text: "设置中心 · Qt6"
                                font.family: "Microsoft YaHei UI"
                                font.pixelSize: 11
                                color: win.isDark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.55)
                            }
                        }
                    }

                    NavItem { pageId: "appearance"; label: "外观";       badgeGlyph: "◐"; badgeColor: "#5E5CE6" }
                    NavItem { pageId: "dock";       label: "程序坞";     badgeGlyph: "▬"; badgeColor: "#0A84FF" }
                    NavItem { pageId: "menubar";    label: "菜单栏与任务栏"; badgeGlyph: "▤"; badgeColor: "#32ADE6" }
                    NavItem { pageId: "general";    label: "通用与启动"; badgeGlyph: "⚙"; badgeColor: "#8E8E93" }
                    NavItem { pageId: "about";      label: "关于本机";   badgeGlyph: "i"; badgeColor: "#34C759" }

                    Item { Layout.fillHeight: true }

                    Text {
                        Layout.leftMargin: 6
                        text: "v1.5.0 · Native Shell"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 11
                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.36) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.40)
                    }
                }
            }

            // ---- 右侧内容区 ----
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                // 页面标题栏
                Text {
                    id: pageTitle
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.topMargin: 16
                    anchors.leftMargin: 24
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    color: win.isDark ? "#FFFFFF" : "#0F172A"
                    text: {
                        if (win.currentPage === "appearance") return "外观"
                        if (win.currentPage === "dock") return "程序坞"
                        if (win.currentPage === "menubar") return "菜单栏与任务栏"
                        if (win.currentPage === "general") return "通用与启动"
                        return "关于 MacGlass"
                    }
                }

                Flickable {
                    anchors.top: pageTitle.bottom
                    anchors.topMargin: 14
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 24
                    anchors.rightMargin: 24
                    anchors.bottomMargin: 20
                    contentWidth: width
                    contentHeight: pageStack.implicitHeight + 12
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    ColumnLayout {
                        id: pageStack
                        width: parent.width
                        spacing: 14

                        // ==================== 1. 外观与材质 ====================
                        ColumnLayout {
                            visible: win.currentPage === "appearance"
                            Layout.fillWidth: true
                            spacing: 14

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: appearanceCol.implicitHeight + 28

                                ColumnLayout {
                                    id: appearanceCol
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 12

                                    Text {
                                        text: "外观主题"
                                        font.family: "Microsoft YaHei UI"
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.90)
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        GlassCard {
                                            Layout.fillWidth: true
                                            implicitHeight: 92
                                            interactive: true
                                            active: settingsStore.themeMode !== "light"
                                            hovered: darkOptMa.containsMouse

                                            ColumnLayout {
                                                anchors.centerIn: parent
                                                spacing: 8
                                                Rectangle {
                                                    Layout.alignment: Qt.AlignHCenter
                                                    width: 76; height: 42; radius: 8
                                                    color: "#1C1C22"
                                                    border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.22)
                                                    Rectangle {
                                                        anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                                                        anchors.bottomMargin: 5
                                                        width: 44; height: 8; radius: 4
                                                        color: Qt.rgba(1, 1, 1, 0.22)
                                                    }
                                                }
                                                Text {
                                                    Layout.alignment: Qt.AlignHCenter
                                                    text: "深色外观"
                                                    font.family: "Microsoft YaHei UI"
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                    color: win.isDark ? "#FFFFFF" : "#0F172A"
                                                }
                                            }
                                            MouseArea {
                                                id: darkOptMa
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: settingsStore.themeMode = "dark"
                                            }
                                        }

                                        GlassCard {
                                            Layout.fillWidth: true
                                            implicitHeight: 92
                                            interactive: true
                                            active: settingsStore.themeMode === "light"
                                            hovered: lightOptMa.containsMouse

                                            ColumnLayout {
                                                anchors.centerIn: parent
                                                spacing: 8
                                                Rectangle {
                                                    Layout.alignment: Qt.AlignHCenter
                                                    width: 76; height: 42; radius: 8
                                                    color: "#EEF2F8"
                                                    border.width: 1; border.color: Qt.rgba(0, 0, 0, 0.14)
                                                    Rectangle {
                                                        anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                                                        anchors.bottomMargin: 5
                                                        width: 44; height: 8; radius: 4
                                                        color: Qt.rgba(0, 0, 0, 0.14)
                                                    }
                                                }
                                                Text {
                                                    Layout.alignment: Qt.AlignHCenter
                                                    text: "浅色外观"
                                                    font.family: "Microsoft YaHei UI"
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                    color: win.isDark ? "#FFFFFF" : "#0F172A"
                                                }
                                            }
                                            MouseArea {
                                                id: lightOptMa
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: settingsStore.themeMode = "light"
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ==================== 2. 程序坞 ====================
                        ColumnLayout {
                            visible: win.currentPage === "dock"
                            Layout.fillWidth: true
                            spacing: 14

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: dockSizeCol.implicitHeight

                                ColumnLayout {
                                    id: dockSizeCol
                                    anchors.fill: parent
                                    spacing: 0

                                    MacSliderRow {
                                        title: "程序坞大小"
                                        subtitle: "调整 Dock 图标的基础显示尺寸"
                                        from: 0.6
                                        to: 1.4
                                        stepSize: 0.05
                                        value: settingsStore.dockScale
                                        valueText: Math.round(settingsStore.dockScale * 100) + "%"
                                        onValueEdited: function(v) { settingsStore.dockScale = v }
                                    }
                                    RowDivider {}
                                    ToggleRow {
                                        title: "悬停鱼眼放大"
                                        subtitle: "鼠标划过程序坞时平滑放大附近图标"
                                        checked: settingsStore.dockMagnification
                                        onToggled: function(v) { settingsStore.dockMagnification = v }
                                    }
                                    RowDivider {}
                                    MacSliderRow {
                                        title: "放大倍率"
                                        from: 1.1
                                        to: 2.0
                                        stepSize: 0.05
                                        value: settingsStore.dockMagAmount
                                        enabledControl: settingsStore.dockMagnification
                                        valueText: settingsStore.dockMagAmount.toFixed(2) + "×"
                                        onValueEdited: function(v) { settingsStore.dockMagAmount = v }
                                    }
                                }
                            }

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: dockBehaviorCol.implicitHeight

                                ColumnLayout {
                                    id: dockBehaviorCol
                                    anchors.fill: parent
                                    spacing: 0

                                    ToggleRow {
                                        title: "自动隐藏和显示程序坞"
                                        subtitle: "平时收起至屏幕底边，鼠标触底时滑出"
                                        checked: settingsStore.dockAutoHide
                                        onToggled: function(v) { settingsStore.dockAutoHide = v }
                                    }
                                    RowDivider {}
                                    MacSliderRow {
                                        title: "自动隐藏延迟"
                                        from: 0.2
                                        to: 3.0
                                        stepSize: 0.1
                                        value: settingsStore.dockHideDelay
                                        enabledControl: settingsStore.dockAutoHide || settingsStore.fullscreenAutoHide
                                        valueText: settingsStore.dockHideDelay.toFixed(1) + " 秒"
                                        onValueEdited: function(v) { settingsStore.dockHideDelay = v }
                                    }
                                    RowDivider {}
                                    ToggleRow {
                                        title: "窗口最大化或全屏时自动隐藏"
                                        subtitle: "看视频或玩全屏游戏时自动避让，不遮挡画面"
                                        checked: settingsStore.fullscreenAutoHide
                                        onToggled: function(v) { settingsStore.fullscreenAutoHide = v }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Item { Layout.fillWidth: true }
                                GlassButton {
                                    text: "恢复默认固定应用"
                                    onClicked: dockController.resetDefaultPinnedApps()
                                }
                            }
                        }

                        // ==================== 3. 菜单栏与任务栏 ====================
                        ColumnLayout {
                            visible: win.currentPage === "menubar"
                            Layout.fillWidth: true
                            spacing: 14

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: menuBarCol.implicitHeight

                                ColumnLayout {
                                    id: menuBarCol
                                    anchors.fill: parent
                                    spacing: 0

                                    ToggleRow {
                                        title: "隐藏 Windows 原生任务栏"
                                        subtitle: "开启后由 MacGlass 程序坞替代任务栏，退出程序时自动无条件还原"
                                        checked: settingsStore.hideWindowsTaskbar
                                        onToggled: function(v) { settingsStore.hideWindowsTaskbar = v }
                                    }
                                    RowDivider {}
                                    ToggleRow {
                                        title: "窗口最大化时菜单栏切换实底"
                                        subtitle: "当有应用窗口最大化时，顶部 24px 菜单栏自动加深背景以提升可读性"
                                        checked: settingsStore.maximizeCoversMenubar
                                        onToggled: function(v) { settingsStore.maximizeCoversMenubar = v }
                                    }
                                }
                            }
                        }

                        // ==================== 4. 通用与启动 ====================
                        ColumnLayout {
                            visible: win.currentPage === "general"
                            Layout.fillWidth: true
                            spacing: 14

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: generalCol.implicitHeight

                                ColumnLayout {
                                    id: generalCol
                                    anchors.fill: parent
                                    spacing: 0

                                    ToggleRow {
                                        title: "开机自动启动 MacGlass"
                                        subtitle: "写入当前用户启动项（HKCU\\...\\Run），卸载时自动清理"
                                        checked: settingsStore.autoStart
                                        onToggled: function(v) { settingsStore.autoStart = v }
                                    }
                                }
                            }

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: actionsCol.implicitHeight + 24

                                ColumnLayout {
                                    id: actionsCol
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 10

                                    Text {
                                        text: "快捷操作"
                                        font.family: "Microsoft YaHei UI"
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.90)
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        GlassButton {
                                            text: "打开配置目录"
                                            onClicked: settingsStore.openConfigDir()
                                        }
                                        GlassButton {
                                            text: "打开 Windows 系统设置"
                                            onClicked: menuBarController.openSystemSettings()
                                        }
                                        Item { Layout.fillWidth: true }
                                        GlassButton {
                                            text: "退出并还原任务栏"
                                            active: true
                                            onClicked: {
                                                win.hide()
                                                menuBarController.requestAppQuit()
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ==================== 5. 关于 MacGlass ====================
                        ColumnLayout {
                            visible: win.currentPage === "about"
                            Layout.fillWidth: true
                            spacing: 14

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: aboutCol.implicitHeight + 36

                                ColumnLayout {
                                    id: aboutCol
                                    anchors.fill: parent
                                    anchors.margins: 18
                                    spacing: 10

                                    Image {
                                        Layout.alignment: Qt.AlignHCenter
                                        source: "image://appicon/builtin/finder"
                                        sourceSize.width: 128
                                        sourceSize.height: 128
                                        width: 64
                                        height: 64
                                        smooth: true
                                        mipmap: true
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "MacGlass"
                                        font.family: "Microsoft YaHei UI"
                                        font.pixelSize: 20
                                        font.weight: Font.Bold
                                        color: win.isDark ? "#FFFFFF" : "#0F172A"
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "版本 1.5.0 · Qt6 C++ / QML 原生桌面外壳"
                                        font.family: "Microsoft YaHei UI"
                                        font.pixelSize: 12
                                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.65) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.65)
                                    }

                                    RowDivider {}

                                    Text {
                                        Layout.fillWidth: true
                                        text: "配置目录：" + settingsStore.configDir
                                        font.family: "Microsoft YaHei UI"
                                        font.pixelSize: 11
                                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
                                        elide: Text.ElideMiddle
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: "原生模块：程序坞（Dock）· 顶部菜单栏（MenuBar）· 灵动岛（Dynamic Island）· 系统托盘（TrayHost）· 通知监听（NotificationListener）"
                                        font.family: "Microsoft YaHei UI"
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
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
