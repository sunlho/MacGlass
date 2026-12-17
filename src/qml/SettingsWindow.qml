import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

Window {
    id: win

    readonly property bool isDark: settingsStore.effectiveDark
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

    function trayFallbackLabel(key) {
        if (key === "ravcpl64") return "Realtek 高清晰音频管理器"
        if (key === "explorer:volume") return "扬声器"
        if (key === "explorer:network") return "网络 Internet 访问"
        if (key === "taskmgr") return "任务管理器"
        if (key === "explorer:battery") return "电源"
        if (key === "explorer:bluetooth") return "蓝牙"
        return key
    }

    function buildTrayManageItems(allIcons, hiddenList) {
        var hiddenSet = {}
        var list = hiddenList || []
        for (var i = 0; i < list.length; ++i) {
            hiddenSet[String(list[i]).toLowerCase()] = true
        }
        var seen = {}
        var out = []
        var icons = allIcons || []
        for (var j = 0; j < icons.length; ++j) {
            var ic = icons[j]
            var k = String(ic.filterKey || "").toLowerCase()
            if (!k || seen[k]) continue
            seen[k] = true
            out.push({
                filterKey: k,
                displayName: ic.displayName || trayFallbackLabel(k),
                subtitle: ic.subtitle || ic.processName || k,
                iconUrl: ic.iconUrl || "",
                shown: !hiddenSet[k],
                online: true
            })
        }
        var builtInSet = {
            "ravcpl64": true,
            "explorer:volume": true,
            "explorer:network": true,
            "taskmgr": true
        }
        for (var m = 0; m < list.length; ++m) {
            var ek = String(list[m]).toLowerCase()
            if (!ek || seen[ek] || builtInSet[ek]) continue
            seen[ek] = true
            out.push({
                filterKey: ek,
                displayName: trayFallbackLabel(ek),
                subtitle: "当前未运行 · " + ek,
                iconUrl: "",
                shown: !hiddenSet[ek],
                online: false
            })
        }
        return out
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
    component AppearThumbOption: Item {
        id: opt
        property string mode: "auto"
        property string label: ""
        property bool selected: false
        signal clicked()
        onModeChanged: thumbCanvas.requestPaint()

        Layout.preferredWidth: 78
        implicitWidth: 78
        implicitHeight: 74

        ColumnLayout {
            anchors.fill: parent
            spacing: 2

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 78
                Layout.preferredHeight: 56
                radius: 11
                color: "transparent"
                border.width: 3
                border.color: opt.selected
                              ? (win.isDark ? "#0A6BD6" : "#007AFF")
                              : (optMa.containsMouse
                                 ? (win.isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.10))
                                 : "transparent")

                Behavior on border.color {
                    ColorAnimation { duration: 150 }
                }

                Canvas {
                    id: thumbCanvas
                    anchors.centerIn: parent
                    width: 68
                    height: 46
                    antialiasing: true

                    function roundRectPath(ctx, x, y, w, h, r) {
                        ctx.beginPath()
                        ctx.moveTo(x + r, y)
                        ctx.arcTo(x + w, y, x + w, y + h, r)
                        ctx.arcTo(x + w, y + h, x, y + h, r)
                        ctx.arcTo(x, y + h, x, y, r)
                        ctx.arcTo(x, y, x + w, y, r)
                        ctx.closePath()
                    }

                    function makeGrad160(ctx, x, y, w, h, c1, c2) {
                        var g = ctx.createLinearGradient(x + w * 0.2, y, x + w * 0.8, y + h)
                        g.addColorStop(0, c1)
                        g.addColorStop(1, c2)
                        return g
                    }

                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        var w = 68
                        var h = 46

                        // 外层圆角裁切（7px）
                        ctx.save()
                        roundRectPath(ctx, 0, 0, w, h, 7)
                        ctx.clip()

                        // 壁纸底色（1:1 原版 renderer/settings.html）
                        if (opt.mode === "auto") {
                            ctx.fillStyle = makeGrad160(ctx, 0, 0, 34, h, "#c9d8f5", "#e9c9e4")
                            ctx.fillRect(0, 0, 34, h)
                            ctx.fillStyle = makeGrad160(ctx, 34, 0, 34, h, "#1f2a4a", "#3a2346")
                            ctx.fillRect(34, 0, 34, h)
                        } else if (opt.mode === "light") {
                            ctx.fillStyle = makeGrad160(ctx, 0, 0, w, h, "#c9d8f5", "#e9c9e4")
                            ctx.fillRect(0, 0, w, h)
                        } else {
                            ctx.fillStyle = makeGrad160(ctx, 0, 0, w, h, "#1f2a4a", "#3a2346")
                            ctx.fillRect(0, 0, w, h)
                        }

                        // 顶部菜单栏（h=6）
                        if (opt.mode === "auto") {
                            ctx.fillStyle = "rgba(255, 255, 255, 0.70)"
                            ctx.fillRect(0, 0, 34, 6)
                            ctx.fillStyle = "rgba(30, 30, 34, 0.70)"
                            ctx.fillRect(34, 0, 34, 6)
                        } else if (opt.mode === "light") {
                            ctx.fillStyle = "rgba(255, 255, 255, 0.70)"
                            ctx.fillRect(0, 0, w, 6)
                        } else {
                            ctx.fillStyle = "rgba(30, 30, 34, 0.70)"
                            ctx.fillRect(0, 0, w, 6)
                        }

                        // 迷你窗口卡片（10, 12, 34x26, r=4）
                        ctx.save()
                        roundRectPath(ctx, 10, 12, 34, 26, 4)
                        ctx.clip()
                        if (opt.mode === "auto") {
                            ctx.fillStyle = "#ffffff"
                            ctx.fillRect(10, 12, 17, 26)
                            ctx.fillStyle = "#2c2c30"
                            ctx.fillRect(27, 12, 17, 26)
                        } else if (opt.mode === "light") {
                            ctx.fillStyle = "#ffffff"
                            ctx.fillRect(10, 12, 34, 26)
                        } else {
                            ctx.fillStyle = "#2c2c30"
                            ctx.fillRect(10, 12, 34, 26)
                        }
                        // 卡片左上角蓝色强调条（14, 16, 12x3, r=1.5）
                        ctx.fillStyle = "#0a84ff"
                        roundRectPath(ctx, 14, 16, 12, 3, 1.5)
                        ctx.fill()
                        ctx.restore()

                        // 底部 Dock（22, 38, 24x5, r=2）
                        ctx.save()
                        roundRectPath(ctx, 22, 38, 24, 5, 2)
                        ctx.clip()
                        if (opt.mode === "auto") {
                            ctx.fillStyle = "rgba(255, 255, 255, 0.75)"
                            ctx.fillRect(22, 38, 12, 5)
                            ctx.fillStyle = "rgba(40, 40, 44, 0.75)"
                            ctx.fillRect(34, 38, 12, 5)
                        } else if (opt.mode === "light") {
                            ctx.fillStyle = "rgba(255, 255, 255, 0.75)"
                            ctx.fillRect(22, 38, 24, 5)
                        } else {
                            ctx.fillStyle = "rgba(40, 40, 44, 0.75)"
                            ctx.fillRect(22, 38, 24, 5)
                        }
                        ctx.restore()

                        ctx.restore()

                        // 缩略图细边框
                        roundRectPath(ctx, 0.5, 0.5, w - 1, h - 1, 6.5)
                        ctx.strokeStyle = "rgba(0, 0, 0, 0.25)"
                        ctx.lineWidth = 1
                        ctx.stroke()
                    }
                }
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: opt.label
                font.family: "Microsoft YaHei UI"
                font.pixelSize: 11
                font.weight: opt.selected ? Font.DemiBold : Font.Normal
                color: opt.selected
                       ? (win.isDark ? Qt.rgba(1, 1, 1, 0.88) : Qt.rgba(0, 0, 0, 0.85))
                       : (win.isDark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.50))
            }
        }

        MouseArea {
            id: optMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: opt.clicked()
        }
    }

    Item {
        id: frameRoot
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: win.hide()

        // 1:1 复刻原版 renderer/settings.html 主窗口底色（外圈 1px 内描边盖在最上层避免与侧栏产生 1px 阶梯）
        Rectangle {
            anchors.fill: parent
            radius: win.windowRadius
            color: win.isDark ? "#1E1E20" : "#F5F5F7"
            antialiasing: true
        }

        // 顶部可拖动标题栏区域（左侧留出红黄绿交通灯点击区）
        Item {
            id: titleDragBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.leftMargin: 76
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
            anchors.margins: 1
            spacing: 0

            // ---- 左侧栏（1:1 复刻原版 --sb-bg） ----
            Rectangle {
                Layout.preferredWidth: 206
                Layout.fillHeight: true
                color: win.isDark ? "#2A2A2D" : "#E8E8EC"
                radius: win.windowRadius - 1

                // 补齐右侧两个直角，只保留左侧上下大圆角
                Rectangle {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: win.windowRadius - 1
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
                                implicitHeight: appearanceRow.implicitHeight + 24

                                RowLayout {
                                    id: appearanceRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    anchors.topMargin: 12
                                    anchors.bottomMargin: 12
                                    spacing: 16

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: 2

                                        Text {
                                            text: "外观"
                                            font.family: "Microsoft YaHei UI"
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                            color: win.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.92)
                                        }
                                        Text {
                                            text: settingsStore.themeMode === "auto"
                                                  ? ("跟随 Windows 主题（当前：" + (win.isDark ? "深色" : "浅色") + "）")
                                                  : "切换浅色、深色或跟随系统自动调整"
                                            font.family: "Microsoft YaHei UI"
                                            font.pixelSize: 11
                                            color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
                                            wrapMode: Text.WordWrap
                                            Layout.fillWidth: true
                                        }
                                    }

                                    RowLayout {
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: 4

                                        AppearThumbOption {
                                            mode: "auto"
                                            label: "自动"
                                            selected: settingsStore.themeMode === "auto"
                                            onClicked: settingsStore.themeMode = "auto"
                                        }
                                        AppearThumbOption {
                                            mode: "light"
                                            label: "浅色"
                                            selected: settingsStore.themeMode === "light"
                                            onClicked: settingsStore.themeMode = "light"
                                        }
                                        AppearThumbOption {
                                            mode: "dark"
                                            label: "深色"
                                            selected: settingsStore.themeMode !== "light" && settingsStore.themeMode !== "auto"
                                            onClicked: settingsStore.themeMode = "dark"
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

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 4
                                spacing: 2
                                Text {
                                    text: "系统托盘图标"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    color: win.isDark ? Qt.rgba(1, 1, 1, 0.90) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.90)
                                }
                                Text {
                                    text: "开启后在顶部菜单栏右侧显示，关闭则隐藏（不影响后台运行与程序坞唤醒）"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 11
                                    color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            GlassCard {
                                Layout.fillWidth: true
                                implicitHeight: trayFilterCol.implicitHeight

                                ColumnLayout {
                                    id: trayFilterCol
                                    anchors.fill: parent
                                    spacing: 0

                                    Repeater {
                                        model: win.buildTrayManageItems(trayHost.allIcons, settingsStore.hiddenTrayApps)
                                        delegate: ColumnLayout {
                                            required property var modelData
                                            required property int index
                                            Layout.fillWidth: true
                                            spacing: 0

                                            RowDivider { visible: index > 0 }

                                            Item {
                                                Layout.fillWidth: true
                                                implicitHeight: 52

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 14
                                                    anchors.rightMargin: 14
                                                    spacing: 12

                                                    Rectangle {
                                                        Layout.preferredWidth: 24
                                                        Layout.preferredHeight: 24
                                                        radius: 6
                                                        color: win.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.06)
                                                        Layout.alignment: Qt.AlignVCenter

                                                        Image {
                                                            anchors.centerIn: parent
                                                            width: 16
                                                            height: 16
                                                            sourceSize.width: 32
                                                            sourceSize.height: 32
                                                            fillMode: Image.PreserveAspectFit
                                                            smooth: true
                                                            visible: modelData.iconUrl.length > 0
                                                            source: modelData.iconUrl
                                                        }

                                                        Text {
                                                            anchors.centerIn: parent
                                                            visible: modelData.iconUrl.length === 0
                                                            text: "•"
                                                            font.family: "Microsoft YaHei UI"
                                                            font.pixelSize: 14
                                                            color: win.isDark ? Qt.rgba(1, 1, 1, 0.45) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.45)
                                                        }
                                                    }

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 2
                                                        opacity: modelData.online ? 1.0 : 0.65

                                                        Text {
                                                            text: modelData.displayName
                                                            font.family: "Microsoft YaHei UI"
                                                            font.pixelSize: 13
                                                            font.weight: Font.Medium
                                                            elide: Text.ElideRight
                                                            Layout.fillWidth: true
                                                            color: win.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.92)
                                                        }
                                                        Text {
                                                            text: modelData.subtitle
                                                            font.family: "Microsoft YaHei UI"
                                                            font.pixelSize: 11
                                                            elide: Text.ElideRight
                                                            Layout.fillWidth: true
                                                            color: win.isDark ? Qt.rgba(1, 1, 1, 0.56) : Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.56)
                                                        }
                                                    }

                                                    MacSwitch {
                                                        checked: modelData.shown
                                                        onToggled: function(v) {
                                                            settingsStore.setTrayAppHidden(modelData.filterKey, !v)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Item { Layout.fillWidth: true }
                                GlassButton {
                                    text: "恢复默认隐藏"
                                    onClicked: settingsStore.resetDefaultHiddenTrayApps()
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
                                    RowDivider {}
                                    ToggleRow {
                                        title: "单击壁纸以显示桌面"
                                        subtitle: "点击桌面空白处将窗口推向屏幕边缘，再点一次或切回应用时恢复"
                                        checked: settingsStore.clickWallpaperReveal
                                        onToggled: function(v) { settingsStore.clickWallpaperReveal = v }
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

        // 窗口边缘 1px 内描边，盖在侧边栏与内容区之上（1:1 复刻原版 .st-window::after）
        Rectangle {
            anchors.fill: parent
            radius: win.windowRadius
            color: "transparent"
            border.width: 1
            border.color: win.isDark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.16)
            antialiasing: true
            z: 60
        }
    }
}
