import QtQuick
import QtQuick.Controls
import "components"
import QtQuick.Layouts

Window {
    id: root

    // ---- 多显示器底边跟随 ----
    property int activeScreenIndex: 0
    readonly property var targetScreen: {
        var list = Qt.application.screens
        if (!list || list.length === 0) return Screen
        var idx = Math.max(0, Math.min(list.length - 1, activeScreenIndex))
        return list[idx]
    }
    readonly property real screenW: targetScreen ? targetScreen.width : Screen.width
    readonly property real screenH: targetScreen ? targetScreen.height : Screen.height
    readonly property real screenX: targetScreen ? targetScreen.virtualX : 0
    readonly property real screenY: targetScreen ? targetScreen.virtualY : 0
    readonly property real screenAvailH: targetScreen ? targetScreen.desktopAvailableHeight : Screen.desktopAvailableHeight

    readonly property bool isDark: settingsStore.themeMode !== "light"

    // 原版 applySizing() 小屏防溢出自适应缩放
    readonly property int totalItemCount: dockController.pinnedItems.length
                                          + dockController.runningItems.length
                                          + dockController.minimizedItems.length + 2
    readonly property int dividerCount: dockController.runningItems.length > 0 ? 2 : 1
    readonly property real baseTile: {
        var want = Math.max(28, Math.min(84, Math.round(56 * settingsStore.dockScale)))
        if (totalItemCount > 0 && screenW > 320) {
            var availW = screenW * 0.92 - dividerCount * Math.round(want * 0.46) - 28
            var fit = Math.floor(availW / totalItemCount)
            if (fit < want) {
                want = Math.max(28, fit)
            }
        }
        return want
    }
    readonly property real padY: Math.round(baseTile * 0.13)
    readonly property real padX: Math.round(baseTile * 0.09)
    readonly property real floatMargin: Math.round(baseTile * 0.12)
    readonly property real slabHeight: baseTile + padY * 2
    readonly property real dividerWidth: Math.round(baseTile * 0.46)
    readonly property real maxScale: settingsStore.dockMagnification ? Math.max(1.0, Math.min(2.0, settingsStore.dockMagAmount)) : 1.0
    readonly property real magRange: 3.0 // 原版 MAG_RANGE = 3 个格子

    // ---- 持久化的 ListModel（支持原地 Diff，增删单个图标时其余 delegate 零销毁、平滑推开/收拢） ----
    ListModel {
        id: dockModel
    }

    // ---- 排布引擎状态 ----
    property real layA: 0.0
    property real layTarget: 0.0
    property real pointerX: -1e5
    property real smoothX: -1e5
    property bool insideDock: false
    property real restContentWidth: baseTile * 8
    property real extraWidth: 0.0
    property bool growAnimating: false

    // ---- 启动 / 退出 / 自动隐藏状态 ----
    // 注意：绝不能用依赖 slabHeight/floatMargin 的 QML Binding 初始化 shellSlideY，
    // 否则在调整 dockScale 时绑定会重新求值导致整个 Dock 瞬间滑出屏幕外
    property real shellSlideY: 160
    property bool isExiting: false
    property bool bootFinished: false
    property bool edgeRevealed: false
    property bool autoHidden: false

    // ---- 固定图标拖动排序 & 拖出移除状态 ----
    property bool dragActive: false
    property int dragFromIndex: -1
    property int dragTargetIndex: -1
    property string dragItemId: ""
    property string dragItemIcon: ""
    property bool dragItemJail: false
    property real dragGhostX: 0
    property real dragGhostY: 0
    property bool dragWillRemove: false

    property string hoveredTooltip: ""
    property real tooltipCenterX: width / 2
    property string hoveredProcessName: ""
    property real hoveredAnchorX: width / 2
    property string statusBanner: ""
    property var ctxItem: null

    property bool externalDropHovered: false
    property string dropTargetSlotKey: ""
    property bool dropIsPinnable: false

    // ---- 悬停窗口预览卡片（winPopover）& 下载堆栈（dlPopover）状态 ----
    property bool winPopoverOpen: false
    property string winPopoverProc: ""
    property var winPopoverItems: []
    property real winPopoverAnchorX: width / 2
    property int thumbRefreshSeq: 0

    property bool dlPopoverOpen: false
    property real dlFanProgress: 0.0
    property var dlStackItems: []
    property real dlPopoverAnchorX: width / 2

    readonly property bool anyPopoverOpen: winPopoverOpen || dlPopoverOpen
    readonly property real restShellWidth: restContentWidth + padX * 2
    readonly property real maxMagExtraWidth: baseTile * (maxScale - 1.0) * 4.5 + 80
    readonly property real shellRestLeft: (width - restShellWidth) / 2

    // 彻底锁死 OS 窗口宽度与 X 为整个屏幕宽度（透明区 100% 穿透），绝不在动画期间 Resize OS 窗口导致 SwapChain 重建、掉帧或两侧图标拉伸形变
    width: screenW
    // 固定足够容纳悬停预览与下载堆栈的高度，绝不在开关弹窗时改 OS 窗口高度/Y（上方透明区由 hitTestTimer 自动穿透）
    height: Math.min(screenH - 48, 430)
    x: Math.round(screenX)
    y: Math.round(screenY + (settingsStore.hideWindowsTaskbar ? screenH : screenAvailH) - height)
    visible: true
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    title: "MacGlass Dock"

    Component.onCompleted: {
        shellSlideY = slabHeight + floatMargin + 24
        win32Window.applyShellOverlayStyle(root, false)
        syncDockModel(true)
        recomputeLayout()
        bootRevealTimer.start()
    }

    // ---- 1:1 原版 CSS cubic-bezier 求值器（精确复刻 dockSlotIn/Out & dockIconIn/Out） ----
    function evalCubicBezier(t, p1x, p1y, p2x, p2y) {
        if (t <= 0.0) return 0.0
        if (t >= 1.0) return 1.0
        // 牛顿迭代求解 x(u) = t
        var cx = 3.0 * p1x
        var bx = 3.0 * (p2x - p1x) - cx
        var ax = 1.0 - cx - bx
        var cy = 3.0 * p1y
        var by = 3.0 * (p2y - p1y) - cy
        var ay = 1.0 - cy - by
        var u = t
        for (var i = 0; i < 5; ++i) {
            var x = ((ax * u + bx) * u + cx) * u - t
            if (Math.abs(x) < 1e-4) break
            var dx = (3.0 * ax * u + 2.0 * bx) * u + cx
            if (Math.abs(dx) < 1e-5) break
            u -= x / dx
            u = Math.max(0.0, Math.min(1.0, u))
        }
        return ((ay * u + by) * u + cy) * u
    }

    function beginSlotLeave(idx, graceMs) {
        if (idx < 0 || idx >= dockModel.count) return
        var sl = dockModel.get(idx)
        if (sl.leaving) return
        var it = slotRepeater.itemAt(idx)
        dockModel.setProperty(idx, "leaving", true)
        dockModel.setProperty(idx, "leaveGraceUntil", graceMs > 0 ? (Date.now() + graceMs) : 0)
        if (it) {
            it.animType = "leave"
            it.animElapsed = 0.0
            it.leaveStartScale = Math.max(1.0, it.curScale)
            it.leaveStartGrow = Math.max(0.05, it.slotGrow)
        }
        growAnimating = true
    }

    // ---- 将 DockController 三段数据原地 Diff 同步进 dockModel ----
    function buildDesiredSlots() {
        var list = []
        var pinned = dockController.pinnedItems
        var running = dockController.runningItems
        var minimized = dockController.minimizedItems

        for (var i = 0; i < pinned.length; ++i) {
            list.push({
                slotKey: "pinned:" + pinned[i].id,
                kind: "pinned",
                isItem: true,
                pinnedIdx: i,
                itemId: String(pinned[i].id || ""),
                name: String(pinned[i].name || ""),
                target: String(pinned[i].target || ""),
                processName: String(pinned[i].processName || ""),
                exePath: String(pinned[i].exePath || ""),
                iconUrl: String(pinned[i].iconUrl || ""),
                thumbUrl: "",
                useJail: Boolean(pinned[i].useJail),
                running: Boolean(pinned[i].running),
                hwnd: Number(pinned[i].hwnd || 0),
                isVirtual: Boolean(pinned[i].isVirtual)
            })
        }

        if (running.length > 0) {
            list.push({
                slotKey: "div:mid",
                kind: "divider",
                isItem: false,
                pinnedIdx: -1,
                itemId: "", name: "", target: "", processName: "", exePath: "",
                iconUrl: "", thumbUrl: "", useJail: false, running: false, hwnd: 0, isVirtual: false
            })
            for (var j = 0; j < running.length; ++j) {
                list.push({
                    slotKey: "running:" + running[j].processName,
                    kind: "running",
                    isItem: true,
                    pinnedIdx: -1,
                    itemId: String(running[j].id || ""),
                    name: String(running[j].name || ""),
                    target: "",
                    processName: String(running[j].processName || ""),
                    exePath: String(running[j].exePath || ""),
                    iconUrl: String(running[j].iconUrl || ""),
                    thumbUrl: "",
                    useJail: Boolean(running[j].useJail),
                    running: true,
                    hwnd: Number(running[j].hwnd || 0),
                    isVirtual: false
                })
            }
        }

        list.push({
            slotKey: "div:right",
            kind: "divider",
            isItem: false,
            pinnedIdx: -1,
            itemId: "", name: "", target: "", processName: "", exePath: "",
            iconUrl: "", useJail: false, running: false, hwnd: 0, isVirtual: false
        })

        for (var k = 0; k < minimized.length; ++k) {
            list.push({
                slotKey: "min:" + minimized[k].hwnd,
                kind: "minimized",
                isItem: true,
                pinnedIdx: -1,
                itemId: String(minimized[k].id || ""),
                name: String(minimized[k].name || ""),
                target: "",
                processName: String(minimized[k].processName || ""),
                exePath: String(minimized[k].exePath || ""),
                iconUrl: String(minimized[k].iconUrl || ""),
                thumbUrl: String(minimized[k].thumbUrl || ""),
                useJail: Boolean(minimized[k].useJail),
                running: false,
                hwnd: Number(minimized[k].hwnd || 0),
                isVirtual: false
            })
        }

        list.push({
            slotKey: "sys:downloads",
            kind: "downloads",
            isItem: true,
            pinnedIdx: -1,
            itemId: "downloads", name: "下载", target: "", processName: "", exePath: "",
            iconUrl: "image://appicon/builtin/downloads", thumbUrl: "", useJail: false, running: false, hwnd: 0, isVirtual: false
        })

        list.push({
            slotKey: "sys:trash",
            kind: "trash",
            isItem: true,
            pinnedIdx: -1,
            itemId: "trash",
            name: dockController.recycleCount > 0 ? ("废纸篓 (" + dockController.recycleCount + ")") : "废纸篓",
            target: "", processName: "", exePath: "",
            iconUrl: dockController.recycleCount > 0 ? "image://appicon/builtin/trashFull" : "image://appicon/builtin/trashEmpty",
            thumbUrl: "",
            useJail: false, running: false, hwnd: 0, isVirtual: false
        })
        return list
    }

    function syncDockModel(initial) {
        var desired = buildDesiredSlots()
        var desiredMap = {}
        for (var i = 0; i < desired.length; ++i) {
            desiredMap[desired[i].slotKey] = desired[i]
        }

        // 1. 标记已消失的槽位为 leaving（1:1 原版 dock-leave：280ms 缩小淡出 + 360ms 槽位收拢）
        var nowMs = Date.now()
        for (var m = 0; m < dockModel.count; ++m) {
            var cur = dockModel.get(m)
            if (!desiredMap[cur.slotKey]) {
                if (initial) {
                    dockModel.remove(m)
                    --m
                } else if (!cur.leaving) {
                    beginSlotLeave(m, 0)
                }
            }
        }

        // 2. 更新已有槽位或按正确顺序插入新槽位
        var insertCursor = 0
        for (var d = 0; d < desired.length; ++d) {
            var item = desired[d]
            var foundIdx = -1
            for (var scan = 0; scan < dockModel.count; ++scan) {
                if (dockModel.get(scan).slotKey === item.slotKey) {
                    foundIdx = scan
                    break
                }
            }
            if (foundIdx >= 0) {
                var existing = dockModel.get(foundIdx)
                // 若正在主动点击还原的宽限期内（等待 Win32 刷新），不要打断正在播放的离开动画
                if (existing.leaving && existing.leaveGraceUntil > nowMs) {
                    while (insertCursor < dockModel.count && dockModel.get(insertCursor).leaving) {
                        ++insertCursor
                    }
                    continue
                }
                if (foundIdx !== insertCursor) {
                    dockModel.move(foundIdx, insertCursor, 1)
                }
                dockModel.setProperty(insertCursor, "pinnedIdx", item.pinnedIdx)
                dockModel.setProperty(insertCursor, "name", item.name)
                dockModel.setProperty(insertCursor, "target", item.target)
                dockModel.setProperty(insertCursor, "exePath", item.exePath)
                dockModel.setProperty(insertCursor, "iconUrl", item.iconUrl)
                dockModel.setProperty(insertCursor, "thumbUrl", item.thumbUrl)
                dockModel.setProperty(insertCursor, "useJail", item.useJail)
                dockModel.setProperty(insertCursor, "running", item.running)
                dockModel.setProperty(insertCursor, "hwnd", item.hwnd)
                if (dockModel.get(insertCursor).leaving) {
                    dockModel.setProperty(insertCursor, "leaving", false)
                    dockModel.setProperty(insertCursor, "leaveGraceUntil", 0)
                    var revIt = slotRepeater.itemAt(insertCursor)
                    if (revIt) {
                        revIt.animType = "enter"
                        revIt.animElapsed = 0.0
                    }
                    growAnimating = true
                }
            } else {
                var animateEnter = !initial && bootFinished
                var rowObj = Object.assign({
                    grow: animateEnter ? 0.01 : 1.0,
                    iconScaleMul: animateEnter ? 0.2 : 1.0,
                    iconOpacity: animateEnter ? 0.0 : 1.0,
                    animType: animateEnter ? "enter" : "none",
                    animElapsed: 0.0,
                    leaveStartScale: 1.0,
                    leaveStartGrow: 1.0,
                    leaveGraceUntil: 0,
                    leaving: false,
                    curX: 0.0,
                    curScale: 1.0,
                    curShift: 0.0,
                    dragOffset: 0.0
                }, item)
                dockModel.insert(insertCursor, rowObj)
                if (animateEnter) {
                    growAnimating = true
                }
            }
            ++insertCursor
            // 跳过紧跟在当前位置后面的 leaving 槽位，保持它们原地收拢
            while (insertCursor < dockModel.count && dockModel.get(insertCursor).leaving) {
                ++insertCursor
            }
        }
        recomputeLayout()
    }

    Connections {
        target: dockController
        function onDockItemsChanged() { root.syncDockModel(false) }
        function onRecycleCountChanged() { root.syncDockModel(false) }
        function onForegroundFullscreenChanged() { root.updateAutoHideState() }
        function onVirtualTargetTriggered(target) {
            if (target === "__spotlight__" || target === "__launchpad__") {
                launchpadController.toggle()
            } else if (target === "__startmenu__") {
                root.showBanner("开始菜单模块迁移中")
            }
        }
    }

    Connections {
        target: settingsStore
        function onSettingsChanged() {
            root.recomputeLayout()
            root.updateAutoHideState()
            root.syncBlurLayer()
        }
    }

    onBaseTileChanged: recomputeLayout()

    Connections {
        target: singleInstance
        function onSecondInstanceActivated(args) {
            root.edgeRevealed = true
            root.updateAutoHideState()
            root.show()
            root.raise()
            root.showBanner("MacGlass 已在运行")
        }
    }

    Connections {
        target: menuBarController
        function onRequestAppQuit() {
            root.requestAnimatedQuit()
        }
    }

    // ---- 模糊底板同步（经典毛玻璃开启 DWM 高斯模糊；Tahoe 液态玻璃整块清澈通透，不垫中间高斯模糊块） ----
    function syncBlurLayer() {
        if (!launchEnableBlur || isExiting || settingsStore.glassStyle !== "classic") {
            dockBlur.hide()
            return
        }
        dockBlur.syncToSlab(
            root,
            dockShell.x + dockSlab.x,
            dockShell.y + dockSlab.y,
            dockSlab.width,
            dockSlab.height,
            dockSlab.radius)
    }

    onShellSlideYChanged: syncBlurLayer()
    onXChanged: syncBlurLayer()
    onYChanged: syncBlurLayer()
    onWidthChanged: syncBlurLayer()
    onHeightChanged: syncBlurLayer()

    // ---- 自动隐藏 & 全屏避让（1:1 复刻原版 dock.js updateAutoHideState） ----
    function updateAutoHideState() {
        if (!bootFinished || isExiting) {
            return
        }
        var autoHideOn = settingsStore.dockAutoHide
        var fsHide = dockController.foregroundFullscreen && settingsStore.fullscreenAutoHide
        var shouldHide = (autoHideOn || fsHide)
            && !insideDock
            && !edgeRevealed
            && !contextMenu.visible
            && !anyPopoverOpen
            && !dragActive

        if (shouldHide === autoHidden) {
            return
        }
        autoHidden = shouldHide
        if (shouldHide) {
            autoHideSlideIn.stop()
            hoveredTooltip = ""
            layTarget = 0.0
            autoHideSlideOut.start()
        } else {
            autoHideSlideOut.stop()
            autoHideSlideIn.start()
        }
    }

    Timer {
        id: edgeHideTimer
        interval: Math.max(300, Math.round(settingsStore.dockHideDelay * 1000))
        repeat: false
        onTriggered: {
            root.edgeRevealed = false
            root.updateAutoHideState()
        }
    }

    Timer {
        id: bootRevealTimer
        interval: 60
        repeat: false
        onTriggered: bootInAnim.start()
    }

    NumberAnimation {
        id: bootInAnim
        target: root
        property: "shellSlideY"
        to: 0
        duration: 550
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.25, 0.75, 0.35, 1.0, 1.0, 1.0]
        onFinished: {
            root.bootFinished = true
            root.updateAutoHideState()
        }
    }

    NumberAnimation {
        id: autoHideSlideOut
        target: root
        property: "shellSlideY"
        to: root.slabHeight + root.floatMargin + 24
        duration: 400
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.50, 0.0, 0.84, 0.36, 1.0, 1.0]
    }

    NumberAnimation {
        id: autoHideSlideIn
        target: root
        property: "shellSlideY"
        to: 0
        duration: 340
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.22, 1.0, 0.36, 1.0, 1.0, 1.0]
    }

    NumberAnimation {
        id: exitOutAnim
        target: root
        property: "shellSlideY"
        to: root.slabHeight + root.floatMargin + 24
        duration: 340
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.55, 0.0, 0.85, 0.4, 1.0, 1.0]
        onFinished: Qt.quit()
    }

    function requestAnimatedQuit() {
        if (isExiting) {
            return
        }
        isExiting = true
        insideDock = false
        layTarget = 0.0
        hoveredTooltip = ""
        dockBlur.hide()
        exitOutAnim.start()
    }

    function showBanner(msg) {
        statusBanner = msg
        bannerTimer.restart()
    }

    Timer {
        id: bannerTimer
        interval: 2200
        onTriggered: root.statusBanner = ""
    }

    function openDownloadsPopover(anchorX) {
        if (dlPopoverOpen) {
            closeDownloadsFan()
            return
        }
        winPopoverOpen = false
        dlStackItems = dockController.listDownloadsStack(6)
        dlPopoverAnchorX = anchorX
        dlPopoverOpen = true
        dlFanCloseAnim.stop()
        dlFanOpenAnim.restart()
        layTarget = 0.0
        hoveredTooltip = ""
    }

    function closeDownloadsFan() {
        if (!dlPopoverOpen) {
            return
        }
        dlFanOpenAnim.stop()
        dlFanCloseAnim.restart()
    }

    NumberAnimation {
        id: dlFanOpenAnim
        target: root
        property: "dlFanProgress"
        to: 1.0
        duration: 320
        easing.type: Easing.OutBack
        easing.overshoot: 0.75
    }

    NumberAnimation {
        id: dlFanCloseAnim
        target: root
        property: "dlFanProgress"
        to: 0.0
        duration: 200
        easing.type: Easing.InCubic
        onFinished: root.dlPopoverOpen = false
    }

    function openWindowPopoverFor(procName, anchorX) {
        if (!procName || procName.length === 0 || dlPopoverOpen || contextMenu.visible || dragActive) {
            return
        }
        var wins = dockController.windowsForProcess(procName)
        if (!wins || wins.length === 0) {
            winPopoverOpen = false
            return
        }
        thumbRefreshSeq += 1
        winPopoverProc = procName
        winPopoverItems = wins
        winPopoverAnchorX = anchorX
        winPopoverOpen = true
    }

    Timer {
        id: hoverPreviewTimer
        interval: 380
        repeat: false
        onTriggered: {
            if (root.insideDock && root.hoveredProcessName.length > 0 && !root.dlPopoverOpen && !contextMenu.visible && !root.dragActive) {
                root.openWindowPopoverFor(root.hoveredProcessName, root.hoveredAnchorX)
            }
        }
    }

    Timer {
        id: popoverCloseTimer
        interval: 260
        repeat: false
        onTriggered: {
            if (!root.insideDock && !winPopoverHover.hovered) {
                root.winPopoverOpen = false
            }
        }
    }

    // ---- 25ms 全局指针检测：透明区域自动鼠标穿透 + 自动隐藏底边呼出 + 多屏跟随 ----
    Timer {
        id: hitTestTimer
        interval: 25
        running: root.visible && !root.isExiting && !launchpadController.isOpen
        repeat: true
        onTriggered: {
            // 多显示器底边跟随：鼠标碰到任意一块屏底边 6px 时自动切换屏幕（全屏游戏锁定时不跟随，防止游戏被切回桌面）
            if (!root.dragActive && !contextMenu.visible && !root.anyPopoverOpen && !dockController.gameFullscreen) {
                var edgeScr = win32Window.screenIndexAtBottomEdge(6)
                if (edgeScr >= 0 && edgeScr !== root.activeScreenIndex && edgeScr < Qt.application.screens.length) {
                    root.activeScreenIndex = edgeScr
                    root.edgeRevealed = true
                    root.updateAutoHideState()
                }
            }

            // 自动隐藏状态下检测鼠标是否碰到当前屏幕最底边 6px（全屏游戏锁定时不弹出）
            if (root.autoHidden && !root.dragActive && !dockController.gameFullscreen) {
                if (win32Window.isCursorAtBottomEdge(root, 6)) {
                    edgeHideTimer.stop()
                    root.edgeRevealed = true
                    root.updateAutoHideState()
                }
            }

            if (root.autoHidden && root.shellSlideY > root.slabHeight * 0.5) {
                win32Window.setClickThrough(root, true)
                return
            }

            var halfExtra = root.extraWidth / 2.0
            var leftBound = root.shellRestLeft - halfExtra - 6
            var rightBound = root.shellRestLeft + root.restShellWidth + halfExtra + 6
            var magTop = root.height - root.floatMargin - root.padY - root.baseTile * (1.0 + (root.maxScale - 1.0) * root.layA) * 0.96
            var topBound = Math.min(dockShell.y, magTop) - 4

            // 多独立热区检测：Dock 本体、窗口预览面板、下载扇形各行各自成块，周围及左侧透明空白 100% 穿透
            var hitRects = [{
                left: leftBound,
                top: topBound,
                right: rightBound,
                bottom: root.height + 2
            }]

            if (root.winPopoverOpen && winPopover.visible) {
                hitRects.push({
                    left: winPopover.x - 4,
                    top: winPopover.y - 4,
                    right: winPopover.x + winPopover.width + 4,
                    bottom: winPopover.y + winPopover.height + 4
                })
            }
            if (root.dlPopoverOpen && dlPopover.visible) {
                for (var fi = 0; fi < dlFanRepeater.count; ++fi) {
                    var rowIt = dlFanRepeater.itemAt(fi)
                    if (!rowIt) continue
                    hitRects.push({
                        left: dlPopover.x + rowIt.x + rowIt.hitLeft,
                        top: dlPopover.y + rowIt.y,
                        right: dlPopover.x + rowIt.x + rowIt.hitRight,
                        bottom: dlPopover.y + rowIt.y + rowIt.height
                    })
                }
                hitRects.push({
                    left: dlPopover.x + dlOpenMoreItem.x + openMorePill.x - 4,
                    top: dlPopover.y + dlOpenMoreItem.y + openMorePill.y - 4,
                    right: dlPopover.x + dlOpenMoreItem.x + openMorePill.x + openMorePill.width + 4,
                    bottom: dlPopover.y + dlOpenMoreItem.y + openMorePill.y + openMorePill.height + 4
                })
            }

            var inside = win32Window.syncMultiRectHitTest(
                root, hitRects, contextMenu.visible || root.dragActive)

            // 展开下载扇形后，点击热区外部任意位置时穿透点击下层窗口并自动收起扇形
            if (!inside && root.dlPopoverOpen && !dlFanOpenAnim.running && win32Window.isAnyMouseButtonDown()) {
                root.closeDownloadsFan()
            }

            var wantAutoHide = settingsStore.dockAutoHide
                || (dockController.foregroundFullscreen && settingsStore.fullscreenAutoHide)
            var activeNow = inside || contextMenu.visible || root.dragActive || root.dlPopoverOpen

            if (activeNow) {
                edgeHideTimer.stop()
            } else {
                if (root.insideDock) {
                    root.insideDock = false
                    root.layTarget = 0.0
                    root.hoveredTooltip = ""
                    root.hoveredProcessName = ""
                    hoverPreviewTimer.stop()
                }
                if (root.winPopoverOpen && !popoverCloseTimer.running) {
                    popoverCloseTimer.start()
                }
                if (wantAutoHide && !root.autoHidden && !edgeHideTimer.running) {
                    edgeHideTimer.start()
                }
            }
        }
    }

    // ---- 1:1 原版排布引擎（含 grow 平滑推开/收拢 + 拖动让位 + 鱼眼放大） ----
    function recomputeLayout() {
        var n = dockModel.count
        if (n === 0) {
            restContentWidth = baseTile
            extraWidth = 0
            return
        }

        // 先根据每个槽位当前的 grow (0..1) 计算静止排列总宽与各槽位中心
        var xCursor = 0.0
        var restLefts = new Array(n)
        var effWs = new Array(n)
        var restCenters = new Array(n)

        for (var i = 0; i < n; ++i) {
            var sl = dockModel.get(i)
            var it = slotRepeater.itemAt(i)
            var g = it ? it.slotGrow : sl.grow
            var baseW = sl.isItem ? baseTile : dividerWidth
            var effW = baseW * g
            restLefts[i] = xCursor
            effWs[i] = effW
            restCenters[i] = xCursor + effW / 2.0
            xCursor += effW
        }

        restContentWidth = Math.max(baseTile, xCursor)
        var shellLeft = (width - (restContentWidth + padX * 2)) / 2.0

        var A = (dragActive || autoHidden) ? 0.0 : layA
        var M = (A > 0.0 && settingsStore.dockMagnification) ? maxScale : 1.0
        var xr = (smoothX > -1e4 ? smoothX : pointerX) - (shellLeft + padX)

        var scales = new Array(n)
        var rawShifts = new Array(n)
        var cum = 0.0

        for (var j = 0; j < n; ++j) {
            var sl2 = dockModel.get(j)
            var it2 = slotRepeater.itemAt(j)
            var s = 1.0
            if (sl2.leaving) {
                // 离开动画期间沿用点击瞬间的起始缩放，避免从鱼眼放大态突然跳回 1.0
                s = it2 ? it2.leaveStartScale : 1.0
            } else if (sl2.isItem && A > 0.0 && M > 1.0) {
                var t = Math.abs(xr - restCenters[j]) / baseTile
                if (t < magRange) {
                    s = 1.0 + (M - 1.0) * A * 0.5 * (1.0 + Math.cos(Math.PI * t / magRange))
                }
            }
            var ext = sl2.leaving ? 0.0 : (effWs[j] * s - effWs[j])
            scales[j] = s
            rawShifts[j] = cum + ext / 2.0
            cum += ext
        }

        var E = Math.abs(cum) < 0.01 ? 0.0 : cum
        var bestTip = ""
        var bestTipX = width / 2
        var bestProc = ""

        for (var k = 0; k < n; ++k) {
            var sl3 = dockModel.get(k)
            var dx = rawShifts[k] - E / 2.0

            // 固定图标拖动时的实时让位偏移
            var dOff = 0.0
            if (dragActive && sl3.kind === "pinned" && !dragWillRemove && dragFromIndex >= 0 && dragTargetIndex >= 0) {
                var pi = sl3.pinnedIdx
                if (dragFromIndex < dragTargetIndex && pi > dragFromIndex && pi <= dragTargetIndex) {
                    dOff = -baseTile
                } else if (dragFromIndex > dragTargetIndex && pi >= dragTargetIndex && pi < dragFromIndex) {
                    dOff = baseTile
                }
            }

            // 直接更新 delegate 属性（每帧 0 次 ListModel.setProperty，满帧 GPU 合成）
            var it3 = slotRepeater.itemAt(k)
            if (it3) {
                it3.curX = restLefts[k]
                it3.curScale = scales[k]
                it3.curShift = dx
                it3.dragOffset = dOff
            }

            if (insideDock && sl3.isItem && !sl3.leaving && !contextMenu.visible && !dragActive) {
                var curCenter = shellLeft + padX + restCenters[k] + dx
                var halfW = (effWs[k] * scales[k]) / 2.0
                if (pointerX >= curCenter - halfW && pointerX <= curCenter + halfW) {
                    bestTip = sl3.name
                    bestTipX = curCenter
                    if (sl3.running && sl3.processName && sl3.processName.length > 0) {
                        bestProc = sl3.processName
                    }
                }
            }
        }

        extraWidth = E
        hoveredTooltip = bestTip
        if (bestTip.length > 0) {
            tooltipCenterX = bestTipX
        }
        if (bestProc !== hoveredProcessName) {
            hoveredProcessName = bestProc
            hoveredAnchorX = bestTipX
            if (bestProc.length > 0 && !dlPopoverOpen) {
                popoverCloseTimer.stop()
                hoverPreviewTimer.restart()
            } else {
                hoverPreviewTimer.stop()
                if (winPopoverOpen && !winPopoverHover.hovered) {
                    popoverCloseTimer.restart()
                }
            }
        }
        syncBlurLayer()
    }

    // ---- 统一每帧驱动（鱼眼平滑 + 增删槽位 grow 平滑收拢/长出） ----
    FrameAnimation {
        id: layoutAnim
        running: root.insideDock || root.layA > 0.001 || Math.abs(root.layTarget - root.layA) > 0.001 || root.growAnimating || root.dragActive
        onTriggered: {
            var dt = Math.min(64, Math.max(1, frameTime * 1000))
            var tau = root.layTarget > root.layA ? 46.0 : 88.0
            root.layA += (root.layTarget - root.layA) * (1.0 - Math.exp(-dt / tau))
            if (Math.abs(root.layTarget - root.layA) < 0.0018) {
                root.layA = root.layTarget
            }

            if (root.insideDock && root.layA > 0.0 && root.smoothX > -1e4 && Math.abs(root.pointerX - root.smoothX) > 0.12) {
                root.smoothX += (root.pointerX - root.smoothX) * (1.0 - Math.exp(-dt / 14.0))
            } else if (root.insideDock) {
                root.smoothX = root.pointerX
            }

            // 1:1 原版 dockSlotIn/Out & dockIconIn/Out 贝塞尔动画驱动（直接写 delegate 属性，0 次 ListModel.setProperty）
            if (root.growAnimating) {
                var stillGrowing = false
                for (var i = dockModel.count - 1; i >= 0; --i) {
                    var it = slotRepeater.itemAt(i)
                    if (!it) continue
                    if (it.animType === "enter") {
                        var elapsed = it.animElapsed + dt
                        var pSlot = Math.min(1.0, elapsed / 420.0)
                        var gIn = root.evalCubicBezier(pSlot, 0.22, 0.9, 0.3, 1.0)
                        var scEase = root.evalCubicBezier(pSlot, 0.2, 0.9, 0.3, 1.12)
                        var scIn = 0.2 + 0.8 * scEase
                        var opIn = Math.min(1.0, pSlot / 0.6)
                        it.animElapsed = elapsed
                        it.slotGrow = gIn
                        it.iconScaleMul = scIn
                        it.iconOpacity = opIn
                        if (pSlot >= 1.0) {
                            it.animType = "none"
                            it.slotGrow = 1.0
                            it.iconScaleMul = 1.0
                            it.iconOpacity = 1.0
                        } else {
                            stillGrowing = true
                        }
                    } else if (it.animType === "leave") {
                        var elOut = it.animElapsed + dt
                        var pSlotOut = Math.min(1.0, elOut / 360.0)
                        var pIconOut = Math.min(1.0, elOut / 280.0)
                        // dockSlotOut: 0.36s cubic-bezier(0.4, 0, 0.3, 1)
                        var gOut = it.leaveStartGrow * (1.0 - root.evalCubicBezier(pSlotOut, 0.4, 0.0, 0.3, 1.0))
                        // dockIconOut: 0.28s cubic-bezier(0.4, 0, 1, 1) scale 1->0.2, opacity 1->0
                        var kIcon = root.evalCubicBezier(pIconOut, 0.4, 0.0, 1.0, 1.0)
                        var scOut = 1.0 - 0.8 * kIcon
                        var opOut = 1.0 - kIcon
                        it.animElapsed = elOut
                        it.slotGrow = Math.max(0.0, gOut)
                        it.iconScaleMul = Math.max(0.2, scOut)
                        it.iconOpacity = Math.max(0.0, opOut)
                        if (pSlotOut >= 1.0) {
                            dockModel.remove(i)
                        } else {
                            stillGrowing = true
                        }
                    }
                }
                root.growAnimating = stillGrowing
            }

            root.recomputeLayout()
        }
    }

    // ---- 悬停气泡（Tooltip） ----
    Rectangle {
        id: tooltipPill
        readonly property real maxTipW: Math.min(360, root.width - 16)
        visible: !root.autoHidden && !root.dragActive && !root.anyPopoverOpen
                 && (root.statusBanner.length > 0 || (root.insideDock && root.hoveredTooltip.length > 0 && !contextMenu.visible))
        x: Math.max(8, Math.min(root.width - width - 8, root.statusBanner.length > 0 ? (root.width - width) / 2 : root.tooltipCenterX - width / 2))
        y: dockShell.y - height - Math.round(root.baseTile * (root.maxScale - 1.0) * root.layA + 12)
        height: 26
        width: Math.min(maxTipW, tipText.implicitWidth + 24)
        radius: 9
        color: root.isDark ? Qt.rgba(34 / 255, 34 / 255, 38 / 255, 0.90) : Qt.rgba(246 / 255, 246 / 255, 248 / 255, 0.94)
        border.width: 1
        border.color: root.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10)

        Text {
            id: tipText
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            text: root.statusBanner.length > 0 ? root.statusBanner : root.hoveredTooltip
            color: root.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(0, 0, 0, 0.86)
            font.pixelSize: 13
            font.weight: Font.Normal
            horizontalAlignment: Text.AlignHCenter
            maximumLineCount: 1
            elide: Text.ElideRight
        }
    }

    // ---- 顶层静止鼠标追踪层 ----
    Item {
        id: stableHoverZone
        z: 100
        anchors.fill: parent

        HoverHandler {
            blocking: false
            onHoveredChanged: {
                if (!hovered && !root.dragActive) {
                    root.insideDock = false
                    root.layTarget = 0.0
                    root.hoveredTooltip = ""
                }
            }
            onPointChanged: {
                if (root.autoHidden || root.dragActive || root.dlPopoverOpen || contextMenu.visible) {
                    return
                }
                var px = point.position.x
                var py = point.position.y
                var halfExtra = root.extraWidth / 2.0
                var leftBound = root.shellRestLeft - halfExtra - 4
                var rightBound = root.shellRestLeft + root.restShellWidth + halfExtra + 4
                var magTop = root.height - root.floatMargin - root.padY - root.baseTile * (1.0 + (root.maxScale - 1.0) * root.layA) * 0.95
                var topBound = Math.min(dockShell.y, magTop)

                if (px >= leftBound && px <= rightBound && py >= topBound) {
                    if (!root.insideDock) {
                        root.smoothX = px
                    }
                    root.insideDock = true
                    root.pointerX = px
                    root.layTarget = 1.0
                } else {
                    root.insideDock = false
                    root.layTarget = 0.0
                    root.hoveredTooltip = ""
                }
            }
        }
    }

    // ---- Dock 外壳 ----
    Item {
        id: dockShell
        x: root.shellRestLeft
        y: root.height - root.slabHeight - root.floatMargin + root.shellSlideY
        width: root.restShellWidth
        height: root.slabHeight

        // 公共液态玻璃底板（支持 Tahoe 液态透明玻璃 / Classic 经典毛玻璃实时切换）
        GlassSurface {
            id: dockSlab
            x: -root.extraWidth / 2.0
            y: 0
            width: parent.width + root.extraWidth
            height: parent.height
            variant: "dock"
            isDark: root.isDark
            glassStyle: settingsStore.glassStyle
            radius: Math.round(root.baseTile * 0.35)
            showShadow: false

            // 外部文件拖入高亮描边
            Rectangle {
                visible: root.externalDropHovered
                anchors.fill: parent
                radius: dockSlab.radius
                color: "transparent"
                border.width: 2
                border.color: "#0A84FF"
                antialiasing: true
            }
        }

        // 支持从桌面/资源管理器拖入：
        // - .exe / .lnk / 文件夹 → 固定到程序坞
        // - 普通文件拖到任意应用图标上 → 用该应用打开（macOS 原生体验）
        DropArea {
            id: dockDropArea
            anchors.fill: dockSlab

            function extractUrlList(urls) {
                var out = []
                if (!urls) return out
                for (var i = 0; i < urls.length; ++i) {
                    out.push(String(urls[i]))
                }
                return out
            }

            function findOpenTargetAt(dropX, dropY) {
                var p = dockDropArea.mapToItem(dockShell, dropX, dropY)
                for (var i = 0; i < dockModel.count; ++i) {
                    var sl = dockModel.get(i)
                    if (!sl.isItem || sl.leaving || sl.isVirtual) continue
                    if (sl.kind !== "pinned" && sl.kind !== "running" && sl.kind !== "minimized") continue
                    if (sl.iconUrl === "image://appicon/builtin/folder") continue
                    if (sl.target === "ms-settings:" || sl.target === "calc") continue
                    var it = slotRepeater.itemAt(i)
                    if (!it) continue
                    var leftX = it.x + it.curShift
                    var rightX = leftX + it.width
                    if (p.x >= leftX && p.x <= rightX) {
                        return sl
                    }
                }
                return null
            }

            function updateDropHover(drag) {
                var urls = extractUrlList(drag.urls)
                if (urls.length === 0) {
                    root.externalDropHovered = false
                    root.dropTargetSlotKey = ""
                    return
                }
                if (root.dropIsPinnable) {
                    root.externalDropHovered = true
                    root.dropTargetSlotKey = ""
                    root.showBanner("松手固定到程序坞")
                    return
                }
                var hit = findOpenTargetAt(drag.x, drag.y)
                if (hit) {
                    root.externalDropHovered = false
                    root.dropTargetSlotKey = hit.slotKey
                    root.showBanner("用「" + hit.name + "」打开")
                } else {
                    root.externalDropHovered = false
                    root.dropTargetSlotKey = ""
                    root.showBanner("拖到应用图标上以打开")
                }
            }

            onEntered: function(drag) {
                if (drag.hasUrls) {
                    drag.accept(Qt.CopyAction)
                    var urls = extractUrlList(drag.urls)
                    root.dropIsPinnable = dockController.isPinnableDrop(urls)
                    updateDropHover(drag)
                }
            }
            onPositionChanged: function(drag) {
                if (drag.hasUrls) {
                    updateDropHover(drag)
                }
            }
            onExited: {
                root.externalDropHovered = false
                root.dropTargetSlotKey = ""
                root.dropIsPinnable = false
            }
            onDropped: function(drop) {
                var wasPinnable = root.dropIsPinnable
                root.externalDropHovered = false
                root.dropTargetSlotKey = ""
                root.dropIsPinnable = false
                if (!drop.hasUrls) {
                    return
                }
                var urls = extractUrlList(drop.urls)
                if (urls.length === 0) {
                    return
                }

                // 1. 普通文件拖到应用图标上 → 用该应用打开
                if (!wasPinnable) {
                    var hit = findOpenTargetAt(drop.x, drop.y)
                    if (hit) {
                        var ok = dockController.openFilesWithApp(hit.target, hit.exePath, hit.processName, urls)
                        root.showBanner(ok ? ("已用「" + hit.name + "」打开") : ("无法用「" + hit.name + "」打开"))
                    } else {
                        root.showBanner("请将文件拖到应用图标上以打开")
                    }
                    return
                }

                // 2. 应用 / 快捷方式 / 文件夹 → 固定到程序坞
                var addedNames = []
                var rejectedCount = 0
                for (var i = 0; i < urls.length; ++i) {
                    var name = dockController.pinDroppedPath(urls[i])
                    if (name && name.length > 0) {
                        addedNames.push(name)
                    } else {
                        ++rejectedCount
                    }
                }
                if (addedNames.length > 0) {
                    root.showBanner("已固定 " + addedNames.join("、"))
                } else if (rejectedCount > 0) {
                    root.showBanner("仅支持固定应用、快捷方式或文件夹")
                }
            }
        }

        // 所有槽位（持久化 delegate，零重建抖动 + 每帧直写属性零 Model 信号风暴）
        Repeater {
            id: slotRepeater
            model: dockModel
            delegate: Item {
                id: slotItem
                readonly property bool beingDragged: root.dragActive && model.kind === "pinned" && model.pinnedIdx === root.dragFromIndex
                readonly property bool isDropTarget: root.dropTargetSlotKey.length > 0 && root.dropTargetSlotKey === model.slotKey
                property real dropScaleBoost: isDropTarget ? 1.14 : 1.0
                Behavior on dropScaleBoost { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                property real bounceOffset: 0
                property real curX: 0.0
                property real curScale: 1.0
                property real curShift: 0.0
                property real dragOffset: 0.0
                property real slotGrow: model.grow
                property real iconScaleMul: model.iconScaleMul
                property real iconOpacity: model.iconOpacity
                property string animType: model.animType
                property real animElapsed: 0.0
                property real leaveStartScale: 1.0
                property real leaveStartGrow: 1.0
                property real smoothDragOffset: dragOffset

                Behavior on smoothDragOffset {
                    NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                }

                x: root.padX + slotItem.curX
                y: root.padY
                width: (model.isItem ? root.baseTile : root.dividerWidth) * slotItem.slotGrow
                height: root.baseTile

                transform: Translate { x: slotItem.curShift + slotItem.smoothDragOffset }

                // 分隔线
                Rectangle {
                    visible: !model.isItem
                    x: (parent.width - 1) / 2
                    y: root.baseTile * 0.045
                    width: 1
                    height: root.baseTile * 0.91
                    opacity: slotItem.slotGrow
                    color: root.isDark ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(0, 0, 0, 0.32)
                }

                // 图标刚体缩放容器
                Item {
                    id: scaleRig
                    visible: model.isItem
                    x: (parent.width - root.baseTile) / 2
                    y: slotItem.bounceOffset
                    width: root.baseTile
                    height: root.baseTile
                    transformOrigin: Item.Bottom
                    scale: slotItem.curScale * slotItem.iconScaleMul * slotItem.dropScaleBoost
                    opacity: slotItem.beingDragged ? 0.0 : slotItem.iconOpacity

                    Item {
                        id: iconWrap
                        readonly property bool isMinimizedTile: model.kind === "minimized"
                        readonly property bool hasMinThumb: isMinimizedTile && model.thumbUrl && model.thumbUrl.length > 0
                        x: root.baseTile * 0.10
                        y: root.baseTile * 0.10
                        width: root.baseTile * 0.80
                        height: root.baseTile * 0.80
                        opacity: tileMouse.pressed && !root.dragActive ? 0.58 : 1.0

                        // 1. 最小化窗口卡片：有截图时显示真实窗口缩略图，冷启动尚无截图时显示 macOS 迷你窗口占位框 + 右下角应用小图标角标
                        Item {
                            visible: iconWrap.isMinimizedTile
                            anchors.fill: parent

                            // 有真实缩略图
                            Rectangle {
                                visible: iconWrap.hasMinThumb
                                anchors.centerIn: parent
                                width: minThumbImg.paintedWidth + 2
                                height: minThumbImg.paintedHeight + 2
                                radius: Math.max(4, root.baseTile * 0.075)
                                color: Qt.rgba(0.15, 0.15, 0.18, 0.45)
                                border.width: 1
                                border.color: Qt.rgba(1, 1, 1, 0.22)
                            }

                            Image {
                                id: minThumbImg
                                visible: iconWrap.hasMinThumb
                                anchors.fill: parent
                                anchors.margins: 1
                                source: iconWrap.hasMinThumb ? model.thumbUrl : ""
                                sourceSize.width: 256
                                sourceSize.height: 256
                                smooth: true
                                mipmap: true
                                fillMode: Image.PreserveAspectFit
                            }

                            // 冷启动时已最小化的窗口（尚无截图）：macOS 风格迷你窗口框（标题栏 + 三色圆点 + 居中淡色应用水印）
                            Rectangle {
                                visible: !iconWrap.hasMinThumb
                                anchors.centerIn: parent
                                width: parent.width * 0.94
                                height: parent.height * 0.74
                                radius: Math.max(5, root.baseTile * 0.10)
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: root.isDark ? Qt.rgba(0.26, 0.27, 0.31, 0.94) : Qt.rgba(0.96, 0.96, 0.98, 0.96) }
                                    GradientStop { position: 1.0; color: root.isDark ? Qt.rgba(0.16, 0.17, 0.20, 0.94) : Qt.rgba(0.88, 0.89, 0.92, 0.96) }
                                }
                                border.width: 1
                                border.color: root.isDark ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(0, 0, 0, 0.14)
                                clip: true

                                // 顶部迷你标题栏
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    height: Math.max(6, parent.height * 0.24)
                                    color: root.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.06)

                                    Row {
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left
                                        anchors.leftMargin: Math.max(3, parent.height * 0.35)
                                        spacing: Math.max(2, parent.height * 0.24)
                                        readonly property real dotSize: Math.max(2.5, parent.height * 0.36)

                                        Rectangle { width: parent.dotSize; height: parent.dotSize; radius: width / 2; color: "#ff5f57" }
                                        Rectangle { width: parent.dotSize; height: parent.dotSize; radius: width / 2; color: "#febc2e" }
                                        Rectangle { width: parent.dotSize; height: parent.dotSize; radius: width / 2; color: "#28c840" }
                                    }
                                }

                                // 窗口内容区柔和骨架横条
                                Column {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.top: parent.top
                                    anchors.topMargin: Math.max(6, parent.height * 0.24) + Math.max(3, parent.height * 0.12)
                                    anchors.leftMargin: Math.max(4, parent.width * 0.12)
                                    anchors.rightMargin: Math.max(4, parent.width * 0.22)
                                    spacing: Math.max(2.5, parent.height * 0.10)

                                    Rectangle {
                                        width: parent.width * 0.85
                                        height: Math.max(2, parent.height * 0.12)
                                        radius: height / 2
                                        color: root.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.12)
                                    }
                                    Rectangle {
                                        width: parent.width * 0.58
                                        height: Math.max(2, parent.height * 0.12)
                                        radius: height / 2
                                        color: root.isDark ? Qt.rgba(1, 1, 1, 0.11) : Qt.rgba(0, 0, 0, 0.08)
                                    }
                                }
                            }

                            // 右下角应用小图标角标
                            Image {
                                width: parent.width * 0.44
                                height: parent.height * 0.44
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.rightMargin: -2
                                anchors.bottomMargin: -2
                                source: model.iconUrl
                                sourceSize.width: 128
                                sourceSize.height: 128
                                smooth: true
                                mipmap: true
                                fillMode: Image.PreserveAspectFit
                            }
                        }

                        // 2. 常规应用图标（含原版 .jail 浅色圆角白底磁贴）
                        Item {
                            visible: !iconWrap.isMinimizedTile
                            anchors.fill: parent

                            Rectangle {
                                visible: model.useJail
                                anchors.fill: parent
                                radius: width * 0.225
                                antialiasing: true
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: "#ffffff" }
                                    GradientStop { position: 1.0; color: "#f1f1f3" }
                                }
                            }

                            Image {
                                readonly property real innerSize: model.useJail ? (parent.width * 0.68) : parent.width
                                x: (parent.width - innerSize) / 2.0
                                y: (parent.height - innerSize) / 2.0
                                width: innerSize
                                height: innerSize
                                source: model.iconUrl
                                sourceSize.width: 256
                                sourceSize.height: 256
                                smooth: true
                                mipmap: true
                                fillMode: Image.PreserveAspectFit
                            }
                        }

                        // 外部文件悬停准备用此应用打开时的蓝色高亮光环
                        Rectangle {
                            visible: slotItem.isDropTarget
                            anchors.fill: parent
                            anchors.margins: -3
                            radius: width * 0.25
                            color: Qt.rgba(10 / 255, 132 / 255, 255 / 255, 0.20)
                            border.width: 2.5
                            border.color: "#0A84FF"
                            antialiasing: true
                        }
                    }

                    MouseArea {
                        id: tileMouse
                        anchors.fill: parent
                        enabled: !model.leaving
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: root.dragActive ? Qt.ClosedHandCursor : Qt.PointingHandCursor

                        property real pressWinX: 0
                        property real pressWinY: 0
                        property bool movedBeyondThreshold: false

                        onPressed: function(mouse) {
                            movedBeyondThreshold = false
                            if (mouse.button === Qt.LeftButton && model.kind === "pinned") {
                                var p = tileMouse.mapToItem(root.contentItem, mouse.x, mouse.y)
                                pressWinX = p.x
                                pressWinY = p.y
                            }
                        }

                        onPositionChanged: function(mouse) {
                            if (!(mouse.buttons & Qt.LeftButton) || model.kind !== "pinned") {
                                return
                            }
                            var p = tileMouse.mapToItem(root.contentItem, mouse.x, mouse.y)
                            if (!root.dragActive) {
                                var dist = Math.hypot(p.x - pressWinX, p.y - pressWinY)
                                if (dist > 8) {
                                    movedBeyondThreshold = true
                                    root.dragActive = true
                                    root.dragFromIndex = model.pinnedIdx
                                    root.dragTargetIndex = model.pinnedIdx
                                    root.dragItemId = model.itemId
                                    root.dragItemIcon = model.iconUrl
                                    root.dragItemJail = model.useJail
                                    root.layTarget = 0.0
                                    root.hoveredTooltip = ""
                                }
                            }
                            if (root.dragActive) {
                                root.dragGhostX = p.x
                                root.dragGhostY = p.y
                                var liftDist = (dockShell.y + root.padY + root.baseTile / 2) - p.y
                                root.dragWillRemove = liftDist > root.baseTile * 1.45

                                var relX = p.x - (root.shellRestLeft + root.padX)
                                var pinnedTotal = dockController.pinnedItems.length
                                var idx = Math.floor(relX / root.baseTile)
                                root.dragTargetIndex = Math.max(0, Math.min(pinnedTotal - 1, idx))
                                root.recomputeLayout()
                            }
                        }

                        onReleased: function(mouse) {
                            if (root.dragActive) {
                                var fromIdx = root.dragFromIndex
                                var toIdx = root.dragTargetIndex
                                var removeIt = root.dragWillRemove
                                var removeId = root.dragItemId
                                var gx = root.dragGhostX
                                var gy = root.dragGhostY

                                root.dragActive = false
                                root.dragFromIndex = -1
                                root.dragTargetIndex = -1
                                root.dragWillRemove = false

                                if (removeIt && removeId.length > 0) {
                                    poofEffect.trigger(gx, gy)
                                    dockController.unpinApp(removeId)
                                } else if (fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx) {
                                    dockController.reorderPinnedApp(fromIdx, toIdx)
                                }
                                root.recomputeLayout()
                                return
                            }

                            if (movedBeyondThreshold) {
                                return
                            }

                            if (mouse.button === Qt.LeftButton) {
                                root.winPopoverOpen = false
                                if (model.kind === "pinned") {
                                    root.dlPopoverOpen = false
                                    if (!model.running && !model.isVirtual) {
                                        bounceAnim.restart()
                                    }
                                    dockController.activatePinned(model.itemId, model.target, model.hwnd)
                                } else if (model.kind === "running") {
                                    root.dlPopoverOpen = false
                                    dockController.activateWindow(model.hwnd)
                                } else if (model.kind === "minimized") {
                                    root.dlPopoverOpen = false
                                    // 立即触发 1:1 原版 dock-leave 缩小淡出 + 槽位收拢动画（不等轮询）
                                    var targetHwnd = model.hwnd
                                    root.beginSlotLeave(index, 900)
                                    dockController.activateWindow(targetHwnd)
                                } else if (model.kind === "downloads") {
                                    var dlCenter = slotItem.mapToItem(root.contentItem, slotItem.width / 2, 0).x
                                    root.openDownloadsPopover(dlCenter)
                                } else if (model.kind === "trash") {
                                    root.dlPopoverOpen = false
                                    dockController.openRecycleBin()
                                }
                            } else if (mouse.button === Qt.RightButton) {
                                var pos = slotItem.mapToItem(root.contentItem, mouse.x, mouse.y)
                                root.ctxItem = {
                                    kind: model.kind,
                                    id: model.itemId,
                                    name: model.name,
                                    target: model.target,
                                    processName: model.processName,
                                    exePath: model.exePath,
                                    hwnd: model.hwnd,
                                    isVirtual: model.isVirtual
                                }
                                contextMenu.popup(pos.x, pos.y)
                            }
                        }
                    }
                }

                // 底部运行状态小圆点
                Rectangle {
                    visible: model.isItem && model.running && !slotItem.beingDragged && !model.leaving
                    width: Math.max(4, Math.round(root.baseTile * 0.085))
                    height: width
                    radius: width / 2
                    x: (parent.width - width) / 2
                    y: Math.round(root.baseTile * 0.90 + (root.baseTile * 0.10 + root.padY - height) * 0.45)
                    opacity: slotItem.slotGrow
                    color: root.isDark ? Qt.rgba(1, 1, 1, 0.82) : Qt.rgba(0, 0, 0, 0.78)
                }

                SequentialAnimation {
                    id: bounceAnim
                    loops: 2
                    NumberAnimation { target: slotItem; property: "bounceOffset"; to: -Math.round(root.baseTile * 0.34); duration: 165; easing.type: Easing.OutQuad }
                    NumberAnimation { target: slotItem; property: "bounceOffset"; to: 0; duration: 165; easing.type: Easing.InQuad }
                }
            }
        }
    }

    // ---- 悬停窗口预览卡片面板（winPopover） ----
    Rectangle {
        id: winPopover
        z: 140
        visible: root.winPopoverOpen && root.winPopoverItems.length > 0 && !root.autoHidden
        width: Math.min(root.width - 16, winCardsRow.implicitWidth + 24)
        height: 162
        x: Math.max(8, Math.min(root.width - width - 8, root.winPopoverAnchorX - width / 2))
        y: dockShell.y - height - Math.round(root.baseTile * (root.maxScale - 1.0) + 14)
        radius: 14
        color: root.isDark ? Qt.rgba(30 / 255, 30 / 255, 34 / 255, 0.92) : Qt.rgba(248 / 255, 248 / 255, 250 / 255, 0.95)
        border.width: 1
        border.color: root.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.12)

        HoverHandler {
            id: winPopoverHover
            onHoveredChanged: {
                if (hovered) {
                    popoverCloseTimer.stop()
                } else if (!root.insideDock) {
                    popoverCloseTimer.restart()
                }
            }
        }

        Flickable {
            anchors.fill: parent
            anchors.margins: 12
            contentWidth: winCardsRow.implicitWidth
            contentHeight: height
            clip: true

            Row {
                id: winCardsRow
                spacing: 10

                Repeater {
                    model: root.winPopoverItems
                    delegate: Rectangle {
                        id: winCard
                        width: 186
                        height: 138
                        radius: 10
                        color: cardMouse.containsMouse
                               ? (root.isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.08))
                               : (root.isDark ? Qt.rgba(1, 1, 1, 0.06) : Qt.rgba(0, 0, 0, 0.04))
                        border.width: 1
                        border.color: root.isDark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.08)

                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.winPopoverOpen = false
                                dockController.activateWindow(modelData.hwnd)
                            }
                        }

                        // 顶部标题与关闭按钮
                        RowLayout {
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.margins: 6
                            height: 20
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                text: modelData.title
                                color: root.isDark ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(0, 0, 0, 0.86)
                                font.pixelSize: 11
                                elide: Text.ElideRight
                                maximumLineCount: 1
                            }

                            Rectangle {
                                width: 16
                                height: 16
                                radius: 8
                                color: closeWinMouse.containsMouse ? "#FF453A" : Qt.rgba(1, 1, 1, 0.16)
                                Text {
                                    anchors.centerIn: parent
                                    text: "×"
                                    color: "#FFFFFF"
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    id: closeWinMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        dockController.closeWindow(modelData.hwnd)
                                        root.winPopoverOpen = false
                                    }
                                }
                            }
                        }

                        // 窗口实时缩略图
                        Image {
                            anchors.top: parent.top
                            anchors.topMargin: 28
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 6
                            source: "image://winthumb/" + modelData.hwnd + "?v=" + root.thumbRefreshSeq
                            sourceSize.width: 320
                            sourceSize.height: 220
                            asynchronous: true
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                        }
                    }
                }
            }
        }
    }

    // ---- 真 macOS 扇形（Fan）下载堆栈展开 ----
    Item {
        id: dlPopover
        z: 145
        visible: root.dlPopoverOpen && !root.autoHidden
        readonly property int itemCount: root.dlStackItems.length
        readonly property real stepY: 46
        // 锚定在下载图标正上方，文件名气泡朝左侧展开（避免裁出屏幕右边缘）
        width: 280
        height: (itemCount + 1) * stepY + 24
        x: Math.max(8, Math.min(root.width - width - 8, root.dlPopoverAnchorX - width + 32))
        y: Math.max(8, dockShell.y - height - 8)

        // 每个文件沿微弯弧线从下载图标弹射展开
        Repeater {
            id: dlFanRepeater
            model: root.dlStackItems
            delegate: Item {
                id: fanRow
                readonly property int revIdx: index // 0 = 最靠近底部 Dock 的最新文件
                readonly property real p: root.dlFanProgress
                readonly property real arcOffsetX: -Math.pow(revIdx, 1.45) * 4.5 * p
                readonly property real targetY: dlPopover.height - (revIdx + 1) * dlPopover.stepY - 4
                readonly property real startY: dlPopover.height + 10
                readonly property real hitLeft: nameBubble.x - 4
                readonly property real hitRight: fanIconBox.x + fanIconBox.width + 4

                width: dlPopover.width
                height: 44
                x: arcOffsetX
                y: startY + (targetY - startY) * p
                opacity: Math.max(0.0, Math.min(1.0, p * 1.35))
                scale: 0.45 + 0.55 * p
                transformOrigin: Item.Right

                // 左侧独立圆角毛玻璃文件名气泡
                Rectangle {
                    id: nameBubble
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: fanIconBox.left
                    anchors.rightMargin: 10
                    width: Math.min(204, fanNameTxt.implicitWidth + 20)
                    height: 26
                    radius: 13
                    color: fanRowMouse.containsMouse
                           ? (root.isDark ? "#0A84FF" : "#007AFF")
                           : (root.isDark ? Qt.rgba(30 / 255, 30 / 255, 34 / 255, 0.88) : Qt.rgba(248 / 255, 248 / 255, 250 / 255, 0.94))
                    border.width: 1
                    border.color: fanRowMouse.containsMouse
                                  ? "transparent"
                                  : (root.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10))

                    Text {
                        id: fanNameTxt
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        text: modelData.name
                        color: fanRowMouse.containsMouse
                               ? "#FFFFFF"
                               : (root.isDark ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(0, 0, 0, 0.86))
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        elide: Text.ElideMiddle
                        maximumLineCount: 1
                    }
                }

                // 右侧略微倾斜的扇形文件大图标（开启 4x MSAA 抗锯齿，彻底消除旋转锯齿）
                Item {
                    id: fanIconBox
                    width: 42
                    height: 42
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    rotation: -revIdx * 2.4 * fanRow.p
                    antialiasing: true
                    layer.enabled: true
                    layer.smooth: true
                    layer.samples: 4

                    Image {
                        anchors.fill: parent
                        source: modelData.iconUrl
                        sourceSize.width: 128
                        sourceSize.height: 128
                        asynchronous: true
                        antialiasing: true
                        smooth: true
                        mipmap: true
                        fillMode: Image.PreserveAspectFit
                    }
                }

                MouseArea {
                    id: fanRowMouse
                    x: nameBubble.x
                    y: 0
                    width: (fanIconBox.x + fanIconBox.width) - nameBubble.x
                    height: parent.height
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        root.closeDownloadsFan()
                        if (mouse.button === Qt.LeftButton) {
                            dockController.openPath(modelData.path)
                        } else if (mouse.button === Qt.RightButton) {
                            dockController.revealInExplorer(modelData.path)
                        }
                    }
                }
            }
        }

        // 扇形最顶端：「在资源管理器中打开 ↗」胶囊
        Item {
            id: dlOpenMoreItem
            readonly property real p: root.dlFanProgress
            readonly property int topIdx: dlPopover.itemCount
            readonly property real targetY: dlPopover.height - (topIdx + 1) * dlPopover.stepY + 4
            readonly property real startY: dlPopover.height + 10

            width: dlPopover.width
            height: 36
            x: -Math.pow(topIdx, 1.45) * 4.5 * p
            y: startY + (targetY - startY) * p
            opacity: Math.max(0.0, Math.min(1.0, p * 1.25))
            scale: 0.5 + 0.5 * p
            transformOrigin: Item.Right

            Rectangle {
                id: openMorePill
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: 10
                width: openMoreTxt.implicitWidth + 24
                height: 28
                radius: 14
                color: openMoreMouse.containsMouse
                       ? (root.isDark ? "#0A84FF" : "#007AFF")
                       : (root.isDark ? Qt.rgba(30 / 255, 30 / 255, 34 / 255, 0.88) : Qt.rgba(248 / 255, 248 / 255, 250 / 255, 0.94))
                border.width: 1
                border.color: openMoreMouse.containsMouse
                              ? "transparent"
                              : (root.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.10))

                Text {
                    id: openMoreTxt
                    anchors.centerIn: parent
                    text: "在资源管理器中打开 ↗"
                    color: openMoreMouse.containsMouse
                           ? "#FFFFFF"
                           : (root.isDark ? Qt.rgba(1, 1, 1, 0.90) : Qt.rgba(0, 0, 0, 0.84))
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: openMoreMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.closeDownloadsFan()
                        dockController.openDownloads()
                    }
                }
            }
        }
    }

    // ---- 拖动中的悬浮图标（Drag Ghost） ----
    Item {
        id: dragGhost
        z: 150
        visible: root.dragActive
        width: root.baseTile * 0.92
        height: root.baseTile * 0.92
        x: root.dragGhostX - width / 2
        y: root.dragGhostY - height / 2
        opacity: root.dragWillRemove ? 0.65 : 0.95
        scale: root.dragWillRemove ? 0.88 : 1.08

        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 120 } }

        Rectangle {
            visible: root.dragItemJail
            anchors.fill: parent
            radius: width * 0.225
            antialiasing: true
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#ffffff" }
                GradientStop { position: 1.0; color: "#f1f1f3" }
            }
        }

        Image {
            readonly property real innerSize: root.dragItemJail ? (parent.width * 0.68) : parent.width
            x: (parent.width - innerSize) / 2
            y: (parent.height - innerSize) / 2
            width: innerSize
            height: innerSize
            source: root.dragItemIcon
            sourceSize.width: 256
            sourceSize.height: 256
            smooth: true
            mipmap: true
            fillMode: Image.PreserveAspectFit
        }

        // 拖出程序坞提示标签
        Rectangle {
            visible: root.dragWillRemove
            anchors.bottom: parent.top
            anchors.bottomMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            width: removeHintTxt.implicitWidth + 16
            height: 22
            radius: 7
            color: Qt.rgba(0.14, 0.14, 0.16, 0.92)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.18)
            Text {
                id: removeHintTxt
                anchors.centerIn: parent
                text: "移除"
                color: "#FFFFFF"
                font.pixelSize: 11
            }
        }
    }

    // ---- macOS 拖出移出「噗」云雾消散动画（Poof） ----
    Item {
        id: poofEffect
        z: 160
        visible: false
        width: 72
        height: 72
        property real progress: 0

        function trigger(cx, cy) {
            x = cx - width / 2
            y = cy - height / 2
            visible = true
            progress = 0
            poofAnim.restart()
        }

        NumberAnimation {
            id: poofAnim
            target: poofEffect
            property: "progress"
            from: 0
            to: 1
            duration: 420
            easing.type: Easing.OutCubic
            onFinished: poofEffect.visible = false
        }

        Repeater {
            model: 6
            delegate: Rectangle {
                readonly property real angle: (index * Math.PI * 2) / 6
                readonly property real dist: poofEffect.progress * 26
                width: 22 * (1.0 - poofEffect.progress * 0.45)
                height: width
                radius: width / 2
                x: poofEffect.width / 2 + Math.cos(angle) * dist - width / 2
                y: poofEffect.height / 2 + Math.sin(angle) * dist - height / 2
                color: Qt.rgba(0.95, 0.96, 0.98, Math.max(0, (1.0 - poofEffect.progress) * 0.85))
            }
        }
    }

    // ---- 统一 macOS 液态玻璃右键菜单（复用 GlassMenu / GlassMenuItem / GlassMenuSeparator） ----
    GlassMenu {
        id: contextMenu
        vibOriginX: root.x - root.screenX
        vibOriginY: root.y - root.screenY
        vibW: root.screenW
        vibH: root.screenH

        readonly property bool isLaunchpadItem: Boolean(root.ctxItem
            && (root.ctxItem.target === "__launchpad__" || root.ctxItem.target === "__spotlight__"))
        readonly property bool hasTopActions: Boolean(root.ctxItem
            && (isLaunchpadItem
                || root.ctxItem.kind === "pinned"
                || root.ctxItem.kind === "running"
                || root.ctxItem.kind === "minimized"
                || root.ctxItem.kind === "downloads"
                || root.ctxItem.kind === "trash"))

        onAboutToShow: {
            root.layTarget = 0.0
            root.hoveredTooltip = ""
        }

        GlassMenuItem {
            text: "打开启动台"
            visible: contextMenu.isLaunchpadItem
            onTriggered: launchpadController.toggle()
        }

        GlassMenuItem {
            text: root.ctxItem && root.ctxItem.hwnd > 0 ? "切换到窗口" : "打开"
            visible: Boolean(root.ctxItem && !contextMenu.isLaunchpadItem
                     && (root.ctxItem.kind === "pinned" || root.ctxItem.kind === "running" || root.ctxItem.kind === "minimized"))
            onTriggered: {
                if (root.ctxItem.kind === "pinned") {
                    dockController.activatePinned(root.ctxItem.id, root.ctxItem.target, root.ctxItem.hwnd)
                } else {
                    dockController.activateWindow(root.ctxItem.hwnd)
                }
            }
        }

        GlassMenuItem {
            text: "新建窗口"
            visible: Boolean(root.ctxItem && root.ctxItem.kind === "pinned" && !root.ctxItem.isVirtual)
            onTriggered: dockController.launchNewWindow(root.ctxItem.target)
        }

        GlassMenuItem {
            text: "在程序坞中保留"
            visible: Boolean(root.ctxItem && root.ctxItem.kind === "running")
            onTriggered: dockController.pinRunningApp(root.ctxItem.name, root.ctxItem.processName, root.ctxItem.exePath)
        }

        GlassMenuItem {
            text: "从程序坞中移出"
            visible: Boolean(root.ctxItem && root.ctxItem.kind === "pinned" && !contextMenu.isLaunchpadItem)
            onTriggered: dockController.unpinApp(root.ctxItem.id)
        }

        GlassMenuItem {
            text: "最小化窗口"
            visible: Boolean(root.ctxItem && root.ctxItem.hwnd > 0 && root.ctxItem.kind !== "minimized")
            onTriggered: dockController.minimizeWindow(root.ctxItem.hwnd)
        }

        GlassMenuItem {
            text: "关闭窗口"
            visible: Boolean(root.ctxItem && root.ctxItem.hwnd > 0)
            onTriggered: dockController.closeWindow(root.ctxItem.hwnd)
        }

        GlassMenuItem {
            text: "打开下载文件夹"
            visible: Boolean(root.ctxItem && root.ctxItem.kind === "downloads")
            onTriggered: dockController.openDownloads()
        }

        GlassMenuItem {
            text: "打开废纸篓"
            visible: Boolean(root.ctxItem && root.ctxItem.kind === "trash")
            onTriggered: dockController.openRecycleBin()
        }

        GlassMenuItem {
            text: "清空废纸篓"
            danger: true
            visible: Boolean(root.ctxItem && root.ctxItem.kind === "trash" && dockController.recycleCount > 0)
            onTriggered: dockController.emptyRecycleBin()
        }

        GlassMenuSeparator {
            visible: contextMenu.hasTopActions
        }

        GlassMenuItem {
            text: "程序坞设置…"
            onTriggered: settingsStore.openSettings("dock")
        }

        GlassMenuItem {
            text: settingsStore.dockAutoHide ? "关闭程序坞自动隐藏" : "开启程序坞自动隐藏"
            onTriggered: dockController.toggleAutoHide()
        }

        GlassMenuItem {
            text: settingsStore.hideWindowsTaskbar ? "显示 Windows 任务栏" : "隐藏 Windows 任务栏"
            onTriggered: dockController.toggleHideTaskbar()
        }

        GlassMenuItem {
            text: root.isDark ? "切换到浅色外观" : "切换到深色外观"
            onTriggered: dockController.toggleTheme()
        }

        GlassMenuItem {
            text: "恢复默认固定应用"
            onTriggered: dockController.resetDefaultPinnedApps()
        }

        GlassMenuSeparator {}

        GlassMenuItem {
            text: "退出 MacGlass"
            danger: true
            onTriggered: root.requestAnimatedQuit()
        }
    }
}
