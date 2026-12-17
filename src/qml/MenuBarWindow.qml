import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"

Window {
    id: mbRoot

    readonly property int barHeight: 24
    readonly property bool isDark: settingsStore.themeMode !== "light"
    // 配合顶部 24 DIP AppBar 占位：普通最大化窗口紧贴菜单栏下方（菜单栏常驻并切换实底），仅真全屏（F11/视频/游戏）自动向上收起
    readonly property bool coverMode: settingsStore.fullscreenAutoHide && menuBarController.trueFullscreen
    readonly property bool edgeLocked: menuBarController.gameFullscreen
    readonly property bool solidBar: (menuBarController.foregroundMaximized || dockController.foregroundFullscreen || coverMode) && !barAutoHidden
    readonly property color barFg: (solidBar && !isDark) ? Qt.rgba(0, 0, 0, 0.86) : Qt.rgba(1, 1, 1, 0.96)
    readonly property color barPillColor: (solidBar && !isDark) ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(1, 1, 1, 0.22)

    property bool barAutoHidden: false
    property bool topEdgeRevealed: false
    property real barSlideY: -barHeight - 4
    // 全屏隐藏菜单栏时，若灵动岛有通知/HUD/交互展开，仅灵动岛垂出（菜单栏保持隐藏）
    readonly property bool islandPeek: barAutoHidden && (islandController.alertVisible || islandController.hudVisible || dynamicIsland.isInteractiveOpen)
    property bool aboutOpen: false
    property bool quickCcOpen: false
    property bool memPopoverOpen: false
    property real memPopoverX: Math.max(8, width - 224 - 160)
    property real quickCcPopoverX: Math.max(8, width - 248 - 10)
    property var lastForegroundHwnd: menuBarController.foregroundHwnd

    // 仅真正需要菜单栏弹窗/下拉菜单接管整窗输入时才关闭穿透；灵动岛展开时保持左右空白区 100% 穿透
    readonly property bool anyLeftMenuOpen: appleMenu.visible || appMenu.visible || fileMenu.visible
                                            || editMenu.visible || viewMenu.visible || windowMenu.visible
                                            || helpMenu.visible
    readonly property bool anyDropdownOpen: anyLeftMenuOpen || aboutOpen || quickCcOpen || memPopoverOpen
    readonly property bool anyMenuOpen: anyDropdownOpen || dynamicIsland.isInteractiveOpen

    function closeAllLeftMenus() {
        appleMenu.close()
        appMenu.close()
        fileMenu.close()
        editMenu.close()
        viewMenu.close()
        windowMenu.close()
        helpMenu.close()
    }

    function openLeftMenu(menu, anchorItem) {
        var wasOpen = menu.visible
        closeAllPopovers()
        closeAllLeftMenus()
        if (!wasOpen) {
            menu.popup(anchorItem, 0, mbRoot.barHeight + 4)
        }
    }

    function switchLeftMenuOnHover(menu, anchorItem) {
        if (!anyLeftMenuOpen || menu.visible) {
            return
        }
        closeAllLeftMenus()
        menu.popup(anchorItem, 0, mbRoot.barHeight + 4)
    }

    function anchorPopoverX(anchorItem, popW) {
        var cx = anchorItem.mapToItem(mbRoot.contentItem, anchorItem.width / 2, 0).x
        return Math.round(Math.max(8, Math.min(mbRoot.width - popW - 8, cx - popW / 2)))
    }

    x: Screen.virtualX
    y: Screen.virtualY
    width: Screen.width
    height: Screen.height
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    title: "MacGlass MenuBar"

    Component.onCompleted: {
        win32Window.applyShellOverlayStyle(mbRoot, false)
        bootSlideIn.start()
    }

    // 焦点离开菜单栏窗口（例如点击微信/其他应用窗口、点击 Dock 图标或 Alt+Tab 切窗）时自动收起灵动岛
    onActiveChanged: {
        if (!active && dynamicIsland.expanded) {
            dynamicIsland.collapse()
        }
    }

    NumberAnimation {
        id: bootSlideIn
        target: mbRoot
        property: "barSlideY"
        to: 0
        duration: 420
        easing.type: Easing.OutCubic
    }

    NumberAnimation {
        id: barSlideOutAnim
        target: mbRoot
        property: "barSlideY"
        to: -mbRoot.barHeight - 4
        duration: 260
        easing.type: Easing.InCubic
    }

    NumberAnimation {
        id: barSlideInAnim
        target: mbRoot
        property: "barSlideY"
        to: 0
        duration: 240
        easing.type: Easing.OutCubic
    }

    function updateBarAutoHide() {
        var shouldHide = coverMode && !topEdgeRevealed && !anyMenuOpen
        if (shouldHide === barAutoHidden) {
            return
        }
        barAutoHidden = shouldHide
        if (shouldHide) {
            barSlideInAnim.stop()
            barSlideOutAnim.start()
        } else {
            barSlideOutAnim.stop()
            barSlideInAnim.start()
        }
    }

    Connections {
        target: menuBarController
        function onStateChanged() {
            if (menuBarController.foregroundHwnd !== mbRoot.lastForegroundHwnd) {
                mbRoot.lastForegroundHwnd = menuBarController.foregroundHwnd
                if (dynamicIsland.expanded) {
                    dynamicIsland.collapse()
                }
            }
            if (!mbRoot.coverMode || menuBarController.gameFullscreen) {
                mbRoot.topEdgeRevealed = false
                topEdgeDwellTimer.stop()
            }
            mbRoot.updateBarAutoHide()
        }
        function onRequestAppQuit() {
            barSlideInAnim.stop()
            barSlideOutAnim.start()
        }
    }

    Connections {
        target: settingsStore
        function onSettingsChanged() {
            if (!mbRoot.coverMode) {
                mbRoot.topEdgeRevealed = false
                topEdgeDwellTimer.stop()
            }
            mbRoot.updateBarAutoHide()
        }
    }

    // 1:1 原版 450ms 顶边停稳唤出：避免点击浏览器标签页或截图从顶边扫过时误触弹出菜单栏
    Timer {
        id: topEdgeDwellTimer
        interval: 450
        repeat: false
        onTriggered: {
            if (mbRoot.coverMode && mbRoot.barAutoHidden && !mbRoot.edgeLocked
                && win32Window.isCursorAtTopEdge(mbRoot, 2)) {
                topHideTimer.stop()
                mbRoot.topEdgeRevealed = true
                mbRoot.updateBarAutoHide()
            }
        }
    }

    // 25ms 全局指针检测：顶部 24px 菜单栏 + 弹窗区域拦截点击，下方透明区域 100% 鼠标穿透
    Timer {
        id: mbHitTestTimer
        interval: 25
        running: mbRoot.visible
        repeat: true
        onTriggered: {
            if (mbRoot.coverMode && mbRoot.barAutoHidden) {
                if (!mbRoot.edgeLocked && win32Window.isCursorAtTopEdge(mbRoot, 2)) {
                    if (!topEdgeDwellTimer.running) {
                        topEdgeDwellTimer.start()
                    }
                } else {
                    topEdgeDwellTimer.stop()
                }
            } else {
                topEdgeDwellTimer.stop()
            }

            if (mbRoot.barAutoHidden && mbRoot.barSlideY < -mbRoot.barHeight * 0.6 && !mbRoot.anyMenuOpen) {
                if (mbRoot.islandPeek) {
                    // 全屏期间灵动岛弹出通知/HUD：仅灵动岛胶囊范围可点击（例如点开微信通知），顶部其余区 100% 穿透
                    var pLeft = dynamicIsland.x + dynamicIsland.boxX
                    var pTop = dynamicIsland.y + dynamicIsland.boxY
                    var pRight = pLeft + dynamicIsland.boxW
                    var pBottom = pTop + dynamicIsland.boxH
                    win32Window.syncMenuBarHitTest(mbRoot, 0, pLeft, pTop, pRight, pBottom, false)
                } else {
                    win32Window.setClickThrough(mbRoot, true)
                }
                return
            }

            // 精准双矩形热区：仅 24px 菜单栏 + 灵动岛当前胶囊范围拦截鼠标，其余透明区（含灵动岛左右两侧及下方）100% 穿透
            var islLeft = dynamicIsland.x + dynamicIsland.boxX
            var islTop = dynamicIsland.y + dynamicIsland.boxY
            var islRight = islLeft + dynamicIsland.boxW
            var islBottom = islTop + dynamicIsland.boxH
            var inBar = win32Window.syncMenuBarHitTest(
                mbRoot, mbRoot.barHeight + 2,
                islLeft, islTop, islRight, islBottom,
                mbRoot.anyDropdownOpen)

            // 灵动岛展开且鼠标在外部区域点击时，既穿透点中下方应用，又自动平滑收起灵动岛
            if (dynamicIsland.expanded && !inBar && !mbRoot.anyDropdownOpen && win32Window.isAnyMouseButtonDown()) {
                dynamicIsland.collapse()
            }

            // 下拉菜单/状态弹窗展开时，点击屏幕下半部分（MenuBarWindow 之外）自动关闭，不残留打开态
            if (mbRoot.anyDropdownOpen && !win32Window.isCursorInsideWindow(mbRoot) && win32Window.isAnyMouseButtonDown()) {
                mbRoot.closeAllLeftMenus()
                mbRoot.closeAllPopovers()
            }

            if (mbRoot.coverMode && mbRoot.topEdgeRevealed) {
                if (inBar || mbRoot.anyMenuOpen) {
                    topHideTimer.stop()
                } else if (!topHideTimer.running) {
                    topHideTimer.start()
                }
            }
        }
    }

    Timer {
        id: topHideTimer
        interval: 650
        repeat: false
        onTriggered: {
            mbRoot.topEdgeRevealed = false
            mbRoot.updateBarAutoHide()
        }
    }

    function closeAllPopovers() {
        aboutOpen = false
        quickCcOpen = false
        memPopoverOpen = false
        dynamicIsland.collapse()
    }

    // 点击空白透明区域关闭菜单栏弹窗（不含灵动岛，灵动岛外部保持 100% 穿透并在外部点击时自动收起）
    MouseArea {
        anchors.fill: parent
        visible: mbRoot.aboutOpen || mbRoot.quickCcOpen || mbRoot.memPopoverOpen
        onClicked: mbRoot.closeAllPopovers()
    }

    // ---- 灵动岛（位于顶部正中央，共享菜单栏顶层窗口；全屏隐藏时彻底滑出顶部不留黑边，有通知/HUD 时仅灵动岛垂出） ----
    DynamicIsland {
        id: dynamicIsland
        z: 40
        y: (mbRoot.barAutoHidden && !mbRoot.islandPeek) ? (-Math.max(40, dynamicIsland.boxH) - 16) : (mbRoot.islandPeek ? 0 : mbRoot.barSlideY)
        opacity: (mbRoot.barAutoHidden && !mbRoot.islandPeek) ? 0.0 : 1.0
        Behavior on y { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 180 } }
    }

    // ---- 顶部 24px 菜单栏主体 ----
    Item {
        id: barItem
        x: 0
        y: mbRoot.barSlideY
        width: parent.width
        height: mbRoot.barHeight
        opacity: mbRoot.barAutoHidden ? 0.0 : 1.0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        // 默认透明浮于壁纸；覆盖最大化窗口时切换为不透明实底（原版 --bar-solid）
        Rectangle {
            anchors.fill: parent
            color: mbRoot.solidBar
                   ? (mbRoot.isDark ? Qt.rgba(28 / 255, 28 / 255, 32 / 255, 0.96) : Qt.rgba(246 / 255, 246 / 255, 248 / 255, 0.96))
                   : Qt.rgba(0, 0, 0, 0.14)

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                visible: mbRoot.solidBar
                color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.08)
            }
        }

        // ---- 左侧菜单项 ----
        Row {
            id: leftRow
            anchors.left: parent.left
            anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            // Windows 徽标按钮（对应原版 #mb-apple）
            BarPillButton {
                id: btnApple
                active: appleMenu.visible
                onTriggered: mbRoot.openLeftMenu(appleMenu, btnApple)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(appleMenu, btnApple)
                content: Item {
                    width: 14
                    height: 14
                    Grid {
                        anchors.centerIn: parent
                        columns: 2
                        spacing: 1.5
                        Repeater {
                            model: 4
                            Rectangle {
                                width: 5.5
                                height: 5.5
                                radius: 0.8
                                color: mbRoot.barFg
                            }
                        }
                    }
                }
            }

            // 当前前台应用名（加粗）
            BarTextButton {
                id: btnApp
                text: menuBarController.foregroundAppName
                boldText: true
                active: appMenu.visible
                onTriggered: mbRoot.openLeftMenu(appMenu, btnApp)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(appMenu, btnApp)
            }

            BarTextButton {
                id: btnFile
                text: "文件"
                active: fileMenu.visible
                onTriggered: mbRoot.openLeftMenu(fileMenu, btnFile)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(fileMenu, btnFile)
            }

            BarTextButton {
                id: btnEdit
                text: "编辑"
                active: editMenu.visible
                onTriggered: mbRoot.openLeftMenu(editMenu, btnEdit)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(editMenu, btnEdit)
            }

            BarTextButton {
                id: btnView
                text: "显示"
                active: viewMenu.visible
                onTriggered: mbRoot.openLeftMenu(viewMenu, btnView)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(viewMenu, btnView)
            }

            BarTextButton {
                id: btnWindow
                text: "窗口"
                active: windowMenu.visible
                onTriggered: mbRoot.openLeftMenu(windowMenu, btnWindow)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(windowMenu, btnWindow)
            }

            BarTextButton {
                id: btnHelp
                text: "帮助"
                active: helpMenu.visible
                onTriggered: mbRoot.openLeftMenu(helpMenu, btnHelp)
                onHoveredEntered: mbRoot.switchLeftMenuOnHover(helpMenu, btnHelp)
            }
        }

        // ---- 右侧状态区 ----
        Row {
            id: rightRow
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            // 原生接管的系统托盘图标条（微信 / QQ / Clash / 飞书等）
            Row {
                id: trayStrip
                visible: trayHost.icons.length > 0
                spacing: 1
                height: mbRoot.barHeight

                Repeater {
                    model: trayHost.icons
                    delegate: Item {
                        id: trayCell
                        width: 24
                        height: mbRoot.barHeight

                        function syncRect() {
                            var p = trayCell.mapToItem(mbRoot.contentItem, 0, 0)
                            var dpr = Screen.devicePixelRatio || 1.0
                            var l = Math.round((mbRoot.x + p.x) * dpr)
                            var t = Math.round((mbRoot.y + p.y) * dpr)
                            var r = Math.round((mbRoot.x + p.x + trayCell.width) * dpr)
                            var b = Math.round((mbRoot.y + p.y + trayCell.height) * dpr)
                            trayHost.updateIconRect(modelData.id, l, t, r, b)
                        }

                        Component.onCompleted: syncRect()
                        onXChanged: syncRect()

                        Rectangle {
                            anchors.centerIn: parent
                            width: 22
                            height: 20
                            radius: 5
                            color: trayMouse.pressed ? mbRoot.barPillColor : "transparent"
                        }

                        Image {
                            anchors.centerIn: parent
                            width: 15
                            height: 15
                            source: modelData.iconUrl || ""
                            sourceSize.width: 32
                            sourceSize.height: 32
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            smooth: true
                            mipmap: true
                        }

                        ToolTip.visible: trayMouse.containsMouse && (modelData.tip || "").length > 0
                        ToolTip.delay: 450
                        ToolTip.text: modelData.tip || ""

                        MouseArea {
                            id: trayMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: function(mouse) {
                                mbRoot.closeAllPopovers()
                                trayCell.syncRect()
                                var p = trayCell.mapToItem(mbRoot.contentItem, trayCell.width / 2, mbRoot.barHeight)
                                var dpr = Screen.devicePixelRatio || 1.0
                                var px = Math.round((mbRoot.x + p.x) * dpr)
                                var py = Math.round((mbRoot.y + p.y) * dpr)
                                trayHost.clickIcon(
                                    modelData.id,
                                    mouse.button === Qt.RightButton ? "right" : "left",
                                    px, py, false)
                            }
                            onDoubleClicked: function(mouse) {
                                if (mouse.button !== Qt.LeftButton) return
                                mbRoot.closeAllPopovers()
                                trayCell.syncRect()
                                var p = trayCell.mapToItem(mbRoot.contentItem, trayCell.width / 2, mbRoot.barHeight)
                                var dpr = Screen.devicePixelRatio || 1.0
                                var px = Math.round((mbRoot.x + p.x) * dpr)
                                var py = Math.round((mbRoot.y + p.y) * dpr)
                                trayHost.clickIcon(modelData.id, "double", px, py, false)
                            }
                        }
                    }
                }
            }

            // 内存占用（1:1 复刻原版 memorychip 内存条图标 + 百分比：>80% 橙、>90% 红）
            BarPillButton {
                id: btnMem
                width: memRow.implicitWidth + 14
                active: mbRoot.memPopoverOpen
                onClicked: {
                    var next = !mbRoot.memPopoverOpen
                    mbRoot.closeAllPopovers()
                    if (next) {
                        mbRoot.memPopoverX = mbRoot.anchorPopoverX(btnMem, 224)
                    }
                    mbRoot.memPopoverOpen = next
                }

                content: Row {
                    id: memRow
                    spacing: 4

                    // 20×14 memorychip 图标
                    Item {
                        width: 20
                        height: 14
                        anchors.verticalCenter: parent.verticalCenter

                        readonly property int pct: Math.max(0, Math.min(100, menuBarController.memoryPercent))
                        readonly property color fillColor: pct >= 90 ? "#ff453a"
                                                          : (pct >= 80 ? "#ff9f0a" : mbRoot.barFg)

                        // 上下两排共 8 根针脚
                        Repeater {
                            model: [4.5, 7.5, 10.5, 13.5]
                            delegate: Item {
                                required property real modelData
                                Rectangle {
                                    x: modelData
                                    y: 0.6
                                    width: 1.3
                                    height: 2.1
                                    radius: 0.4
                                    color: mbRoot.barFg
                                    opacity: 0.55
                                    antialiasing: true
                                }
                                Rectangle {
                                    x: modelData
                                    y: 11.3
                                    width: 1.3
                                    height: 2.1
                                    radius: 0.4
                                    color: mbRoot.barFg
                                    opacity: 0.55
                                    antialiasing: true
                                }
                            }
                        }

                        // 芯片外框
                        Rectangle {
                            x: 1.1
                            y: 3.1
                            width: 17.8
                            height: 7.8
                            radius: 2
                            color: "transparent"
                            border.width: 1.2
                            border.color: mbRoot.barFg
                            opacity: 0.60
                            antialiasing: true
                        }

                        // 按占用从左往右填充
                        Rectangle {
                            x: 3
                            y: 5
                            width: Math.max(1, (parent.pct / 100.0) * 14.0)
                            height: 4
                            radius: 1
                            color: parent.fillColor
                            antialiasing: true

                            Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                            Behavior on color { ColorAnimation { duration: 180 } }
                        }
                    }

                    Text {
                        text: menuBarController.memoryPercent + "%"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: mbRoot.barFg
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }

            // 电池（笔记本自动显示）
            BarTextButton {
                visible: menuBarController.hasBattery
                text: (menuBarController.batteryCharging ? "⚡" : "") + menuBarController.batteryPercent + "%"
                onClicked: menuBarController.openSystemSettings()
            }

            // 聚焦搜索图标
            BarPillButton {
                onClicked: {
                    mbRoot.closeAllPopovers()
                    dockController.virtualTargetTriggered("__spotlight__")
                }
                content: Item {
                    width: 14
                    height: 14
                    Rectangle {
                        x: 1; y: 1; width: 9; height: 9; radius: 4.5
                        color: "transparent"
                        border.width: 1.6
                        border.color: mbRoot.barFg
                    }
                    Rectangle {
                        x: 9.5; y: 9.5; width: 4.5; height: 1.6; radius: 0.8
                        color: mbRoot.barFg
                        rotation: 45
                    }
                }
            }

            // 控制中心双开关图标
            BarPillButton {
                id: btnCc
                active: mbRoot.quickCcOpen
                onClicked: {
                    var next = !mbRoot.quickCcOpen
                    mbRoot.closeAllPopovers()
                    if (next) {
                        mbRoot.quickCcPopoverX = mbRoot.anchorPopoverX(btnCc, 336)
                        quickCcPopover.openPanel()
                    }
                    mbRoot.quickCcOpen = next
                }
                content: Item {
                    width: 15
                    height: 13
                    // 上：空心开关
                    Rectangle {
                        x: 1; y: 1; width: 13; height: 5; radius: 2.5
                        color: "transparent"
                        border.width: 1.2
                        border.color: mbRoot.barFg
                        Rectangle {
                            x: 1.5; y: 1.2; width: 2.6; height: 2.6; radius: 1.3
                            color: mbRoot.barFg
                        }
                    }
                    // 下：实心开关
                    Rectangle {
                        x: 1; y: 7.5; width: 13; height: 5; radius: 2.5
                        color: mbRoot.barFg
                        Rectangle {
                            x: 8.8; y: 1.2; width: 2.6; height: 2.6; radius: 1.3
                            color: mbRoot.solidBar && !mbRoot.isDark ? "#F6F6F8" : "#1C1C1E"
                        }
                    }
                }
            }

            // 日期与时间
            BarTextButton {
                id: btnClock
                text: menuBarController.clockText
                onClicked: mbRoot.closeAllPopovers()
            }
        }
    }

    // ---- 复用组件：菜单栏文字按钮 / 图标按钮 / Mac 下拉菜单项（1:1 原版 .mb-item 全高 24px 热区 + 按下即开 + 仅打开/按下高亮） ----
    component BarTextButton: Item {
        id: btb
        property string text: ""
        property bool boldText: false
        property bool active: false
        signal clicked()
        signal triggered()
        signal hoveredEntered()

        // 撑满整个 24px 菜单栏高度（屏幕顶边 Fitts's Law 零死区），左右 10px 内边距
        height: mbRoot.barHeight
        width: btbTxt.implicitWidth + 20

        Rectangle {
            anchors.centerIn: parent
            width: parent.width
            height: 22
            radius: 5
            // 1:1 原版 .mb-item.open, .mb-item:active（悬停不高亮，只在打开或按下时亮起胶囊底色）
            color: (btb.active || btbMouse.pressed) ? mbRoot.barPillColor : "transparent"
        }

        Text {
            id: btbTxt
            anchors.centerIn: parent
            text: btb.text
            color: mbRoot.barFg
            font.pixelSize: 13
            font.weight: btb.boldText ? Font.Bold : Font.Medium
        }

        MouseArea {
            id: btbMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.ArrowCursor
            onEntered: btb.hoveredEntered()
            onPressed: {
                btb.triggered()
                btb.clicked()
            }
        }
    }

    component BarPillButton: Item {
        id: bpb
        property bool active: false
        property alias content: bpbHolder.data
        signal clicked()
        signal triggered()
        signal hoveredEntered()

        height: mbRoot.barHeight
        width: 30

        Rectangle {
            anchors.centerIn: parent
            width: parent.width
            height: 22
            radius: 5
            color: (bpb.active || bpbMouse.pressed) ? mbRoot.barPillColor : "transparent"
        }

        Item {
            id: bpbHolder
            anchors.centerIn: parent
            width: childrenRect.width
            height: childrenRect.height
        }

        MouseArea {
            id: bpbMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.ArrowCursor
            onEntered: bpb.hoveredEntered()
            onPressed: {
                bpb.triggered()
                bpb.clicked()
            }
        }
    }

    // ---- 下拉菜单集合（复用统一 GlassMenu / GlassMenuItem / GlassMenuSeparator） ----
    GlassMenu {
        id: appleMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem {
            text: "关于本机"
            onTriggered: mbRoot.aboutOpen = true
        }
        GlassMenuSeparator {}
        GlassMenuItem {
            text: "MacGlass 设置…"
            onTriggered: settingsStore.openSettings("appearance")
        }
        GlassMenuItem {
            text: "Windows 系统设置…"
            onTriggered: menuBarController.openSystemSettings()
        }
        GlassMenuItem {
            text: "任务管理器"
            onTriggered: menuBarController.openTaskManager()
        }
        GlassMenuSeparator {}
        GlassMenuItem {
            text: mbRoot.isDark ? "切换到浅色外观" : "切换到深色外观"
            onTriggered: dockController.toggleTheme()
        }
        GlassMenuItem {
            text: settingsStore.hideWindowsTaskbar ? "显示 Windows 任务栏" : "隐藏 Windows 任务栏"
            onTriggered: dockController.toggleHideTaskbar()
        }
        GlassMenuSeparator {}
        GlassMenuItem {
            text: "锁定屏幕"
            onTriggered: menuBarController.lockScreen()
        }
        GlassMenuItem {
            text: "睡眠"
            onTriggered: menuBarController.sleepSystem()
        }
        GlassMenuItem {
            text: "重新启动…"
            onTriggered: menuBarController.restartSystem()
        }
        GlassMenuItem {
            text: "关机…"
            onTriggered: menuBarController.shutdownSystem()
        }
        GlassMenuSeparator {}
        GlassMenuItem {
            text: "退出 MacGlass"
            danger: true
            onTriggered: menuBarController.requestAppQuit()
        }
    }

    GlassMenu {
        id: appMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem {
            text: "关于 " + menuBarController.foregroundAppName
            enabled: false
        }
        GlassMenuSeparator {}
        GlassMenuItem {
            text: "最小化 " + menuBarController.foregroundAppName
            enabled: menuBarController.foregroundHwnd > 0
            onTriggered: menuBarController.minimizeForeground()
        }
        GlassMenuItem {
            text: "关闭窗口"
            enabled: menuBarController.foregroundHwnd > 0
            onTriggered: menuBarController.closeForeground()
        }
    }

    GlassMenu {
        id: fileMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem { text: "新建窗口"; onTriggered: menuBarController.sendEditShortcut("newWindow") }
        GlassMenuItem { text: "关闭标签页"; onTriggered: menuBarController.sendEditShortcut("closeTab") }
        GlassMenuSeparator {}
        GlassMenuItem { text: "打开下载文件夹"; onTriggered: dockController.openDownloads() }
    }

    GlassMenu {
        id: editMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem { text: "撤销"; onTriggered: menuBarController.sendEditShortcut("undo") }
        GlassMenuSeparator {}
        GlassMenuItem { text: "剪切"; onTriggered: menuBarController.sendEditShortcut("cut") }
        GlassMenuItem { text: "拷贝"; onTriggered: menuBarController.sendEditShortcut("copy") }
        GlassMenuItem { text: "粘贴"; onTriggered: menuBarController.sendEditShortcut("paste") }
        GlassMenuItem { text: "全选"; onTriggered: menuBarController.sendEditShortcut("selectAll") }
    }

    GlassMenu {
        id: viewMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem {
            text: mbRoot.isDark ? "切换到浅色外观" : "切换到深色外观"
            onTriggered: dockController.toggleTheme()
        }
        GlassMenuItem {
            text: settingsStore.glassStyle === "classic" ? "切换 Tahoe 液态玻璃" : "切换经典毛玻璃"
            onTriggered: dockController.toggleGlassStyle()
        }
        GlassMenuItem {
            text: settingsStore.dockAutoHide ? "关闭程序坞自动隐藏" : "开启程序坞自动隐藏"
            onTriggered: dockController.toggleAutoHide()
        }
    }

    GlassMenu {
        id: windowMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem {
            text: "最小化"
            enabled: menuBarController.foregroundHwnd > 0
            onTriggered: menuBarController.minimizeForeground()
        }
        GlassMenuItem {
            text: "缩放 / 还原"
            enabled: menuBarController.foregroundHwnd > 0
            onTriggered: menuBarController.toggleMaximizeForeground()
        }
        GlassMenuSeparator {}
        GlassMenuItem {
            text: "显示桌面"
            onTriggered: menuBarController.minimizeAllWindows()
        }
    }

    GlassMenu {
        id: helpMenu
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        GlassMenuItem {
            text: "关于 MacGlass"
            onTriggered: mbRoot.aboutOpen = true
        }
    }

    // ---- 内存状态小浮窗（复用 GlassSurface + GlassButton） ----
    Item {
        id: memPopover
        visible: mbRoot.memPopoverOpen
        x: mbRoot.memPopoverX
        y: mbRoot.barHeight + 4
        width: 224
        height: 128

        GlassSurface {
            anchors.fill: parent
            variant: "popover"
            isDark: mbRoot.isDark
            vibX: memPopover.x
            vibY: memPopover.y
            vibW: Screen.width
            vibH: Screen.height
            radius: 12
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 6

            Text {
                text: "物理内存占用"
                color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.60) : Qt.rgba(0, 0, 0, 0.55)
                font.pixelSize: 11
            }
            Text {
                text: menuBarController.memorySummary
                color: mbRoot.isDark ? "#FFFFFF" : "#1D1D1F"
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                radius: 7
                color: controlCenter.perfTrimDone
                       ? Qt.rgba(0.19, 0.82, 0.35, 0.22)
                       : (memTrimMouse.containsMouse
                          ? (mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10))
                          : (mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.06)))
                border.width: 1
                border.color: controlCenter.perfTrimDone
                              ? Qt.rgba(0.19, 0.82, 0.35, 0.42)
                              : (mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08))
                opacity: controlCenter.perfTrimming ? 0.6 : 1.0

                Text {
                    anchors.centerIn: parent
                    text: controlCenter.perfTrimText
                    color: controlCenter.perfTrimDone
                           ? (mbRoot.isDark ? "#30D158" : "#1B8F34")
                           : (mbRoot.isDark ? "#FFFFFF" : "#1D1D1F")
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: memTrimMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !controlCenter.perfTrimming
                    onClicked: controlCenter.trimMemory()
                }
            }
            GlassButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                radius: 7
                text: "打开任务管理器"
                onClicked: {
                    mbRoot.memPopoverOpen = false
                    menuBarController.openTaskManager()
                }
            }
        }
    }

    // ---- macOS 27 液态玻璃控制中心 ----
    ControlCenterPanel {
        id: quickCcPopover
        visible: mbRoot.quickCcOpen
        x: mbRoot.quickCcPopoverX
        y: mbRoot.barHeight + 6
        isDark: mbRoot.isDark
        vibX: quickCcPopover.x
        vibY: quickCcPopover.y
        vibW: Screen.width
        vibH: Screen.height
        focus: mbRoot.quickCcOpen
        onCloseRequested: mbRoot.quickCcOpen = false

        Keys.onEscapePressed: {
            if (activeDetail.length > 0) {
                closeDetail()
            } else {
                mbRoot.quickCcOpen = false
            }
        }
    }

    // ---- 「关于本机」液态玻璃弹窗（复用 GlassSurface） ----
    Item {
        id: aboutPopover
        visible: mbRoot.aboutOpen
        x: Math.round((mbRoot.width - width) / 2)
        y: mbRoot.barHeight + 48
        width: 310
        height: 230

        GlassSurface {
            anchors.fill: parent
            variant: "panel"
            isDark: mbRoot.isDark
            vibX: aboutPopover.x
            vibY: aboutPopover.y
            vibW: Screen.width
            vibH: Screen.height
            radius: 16
        }

        // 左上角红点关闭按钮
        Rectangle {
            x: 12; y: 12; width: 12; height: 12; radius: 6
            color: "#FF5F56"
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: mbRoot.aboutOpen = false
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 22
            anchors.topMargin: 32
            spacing: 8

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "MacGlass Desktop"
                color: mbRoot.isDark ? "#FFFFFF" : "#1D1D1F"
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "Qt 6 Native Shell · v1.5.0"
                color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.50)
                font.pixelSize: 12
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0, 0, 0, 0.08)
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 12
                rowSpacing: 6

                Text { text: "系统"; color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.50); font.pixelSize: 12; Layout.alignment: Qt.AlignRight }
                Text { text: menuBarController.osVersionText; color: mbRoot.isDark ? "#FFFFFF" : "#1D1D1F"; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }

                Text { text: "处理器"; color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.50); font.pixelSize: 12; Layout.alignment: Qt.AlignRight }
                Text { text: menuBarController.cpuNameText; color: mbRoot.isDark ? "#FFFFFF" : "#1D1D1F"; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }

                Text { text: "内存"; color: mbRoot.isDark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.50); font.pixelSize: 12; Layout.alignment: Qt.AlignRight }
                Text { text: menuBarController.totalMemoryText; color: mbRoot.isDark ? "#FFFFFF" : "#1D1D1F"; font.pixelSize: 12; Layout.fillWidth: true }
            }

            Item { Layout.fillHeight: true }
        }
    }
}
