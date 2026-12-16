import QtQuick
import QtQuick.Controls
import "components"

// 1:1 复刻 macOS 启动台（全屏模糊壁纸 + 顶部搜索/分类 + 7×5 分页网格 + 文件夹展开 + 编辑模式抖动拖拽 + 右键菜单）
Window {
    id: lpRoot

    readonly property int cols: 7
    readonly property int rows: 5
    readonly property int pageSize: cols * rows
    readonly property int fcols: 5
    readonly property int frowsMax: 3

    // 窗口动画状态
    property bool stageOpen: false
    property bool closing: false
    property int currentPage: 0
    property int kbdIdx: -1
    property bool editMode: false

    // 文件夹状态
    property string openFolderId: ""
    property bool folderVisible: false
    property bool folderOpenAnim: false
    property int folderPage: 0
    property int folderKbdIdx: -1

    // 翻页拖拽状态
    property bool pageDragging: false
    property real pageDragOffset: 0

    // 编辑模式图标拖拽状态
    property bool itemDragging: false
    property bool itemDragInFolder: false
    property int itemDragIdx: -1
    property string itemDragName: ""
    property string itemDragIconUrl: ""
    property string itemDragInitial: ""
    property real itemDragGhostX: 0
    property real itemDragGhostY: 0
    property real itemDragOffX: 0
    property real itemDragOffY: 0
    property int mergeTargetIdx: -1
    property int pendingMergeIdx: -1
    property int edgeFlipDir: 0

    // 右键菜单上下文
    property var ctxTarget: null
    property string ctxKind: "bg" // "app" | "folder" | "bg"
    property double ctxMenuClosedAt: 0

    // 顶部 Toast 提示
    property string toastText: ""
    property bool toastVisible: false

    // 响应式尺寸（与原版 layout() 完全一致）
    readonly property real viewportH: Math.max(200, viewport.height)
    readonly property real padX: Math.max(24, Math.round(width * 0.085))
    readonly property real padY: Math.max(6, Math.round(viewportH * 0.02))
    readonly property real cellW: (width - padX * 2) / cols
    readonly property real cellH: (viewportH - padY * 2) / rows
    readonly property real iconSize: Math.round(Math.max(40, Math.min(cellW * 0.6, cellH * 0.64, 116)))
    readonly property real labelSize: Math.max(11, Math.min(14, Math.round(iconSize * 0.15)))
    readonly property real fcellW: Math.round(iconSize * 1.62)
    readonly property real fcellH: Math.round(iconSize * 1.52)

    readonly property var entries: launchpadController.gridEntries
    readonly property int totalPages: Math.max(1, Math.ceil(entries.length / pageSize))

    // 当前打开的文件夹对象（实时从 entries 中查找，布局改动后自动同步）
    readonly property var activeFolderEntry: {
        if (!openFolderId) return null
        for (var i = 0; i < entries.length; ++i) {
            if (entries[i].isFolder && entries[i].id === openFolderId) {
                return entries[i]
            }
        }
        return null
    }
    readonly property var activeFolderApps: activeFolderEntry ? activeFolderEntry.apps : []
    readonly property int activeFolderRows: Math.max(2, Math.min(frowsMax, Math.ceil(Math.max(1, activeFolderApps.length) / fcols)))
    readonly property int activeFolderPageSize: fcols * activeFolderRows
    readonly property int activeFolderPages: Math.max(1, Math.ceil(Math.max(1, activeFolderApps.length) / activeFolderPageSize))

    // 根据壁纸平均亮度计算压暗透明度（与原版 drawBackdrop 一致）
    readonly property real wallDimAlpha: {
        var c = wallpaperBlur.ambientColor
        var luma = 0.299 * c.r + 0.587 * c.g + 0.114 * c.b
        return Math.max(0.22, Math.min(0.50, 0.25 + (luma - 0.3) * 0.6))
    }

    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    color: "transparent"
    visible: false
    title: "MacGlass Launchpad"

    Component.onCompleted: syncScreenBounds()

    function syncScreenBounds() {
        var s = Qt.application.screens && Qt.application.screens.length > 0 ? Qt.application.screens[0] : Screen
        lpRoot.x = Math.round(s.virtualX)
        lpRoot.y = Math.round(s.virtualY)
        lpRoot.width = Math.round(s.width)
        lpRoot.height = Math.round(s.height)
    }

    function showToast(msg) {
        if (!msg || msg.length === 0) return
        toastText = msg
        toastVisible = true
        toastTimer.restart()
    }

    function goToPage(nextPage) {
        var clamped = Math.max(0, Math.min(totalPages - 1, nextPage))
        currentPage = clamped
        pageDragOffset = 0
    }

    function goToFolderPage(nextPage) {
        folderPage = Math.max(0, Math.min(activeFolderPages - 1, nextPage))
    }

    function enterEditMode() {
        if (editMode || !launchpadController.canEdit) return
        editMode = true
    }

    function exitEditMode() {
        if (!editMode) return
        editMode = false
        cancelItemDrag()
    }

    function openFolder(folderId) {
        if (!folderId) return
        folderCloseTimer.stop()
        openFolderId = folderId
        folderPage = 0
        folderKbdIdx = -1
        folderVisible = true
        folderOpenAnim = false
        Qt.callLater(function() {
            if (folderVisible) folderOpenAnim = true
        })
    }

    function closeFolder(immediate) {
        if (!folderVisible && !openFolderId) return
        folderCloseTimer.stop()
        folderOpenAnim = false
        if (immediate) {
            folderVisible = false
            openFolderId = ""
            folderKbdIdx = -1
        } else {
            folderCloseTimer.restart()
        }
    }

    function beginOpen() {
        var t0 = Date.now()
        closeHideTimer.stop()
        blurCloseTimer.stop()
        closing = false
        syncScreenBounds()
        closeFolder(true)
        exitEditMode()
        launchpadController.searchQuery = ""
        searchInput.text = ""
        currentPage = 0
        kbdIdx = -1
        pageDragOffset = 0
        stageOpen = false
        visible = true
        raise()
        requestActivate()
        keyScope.forceActiveFocus()
        Qt.callLater(function() {
            if (!closing) stageOpen = true
            if (typeof perfMonitor !== "undefined") {
                perfMonitor.record("lp.open", Date.now() - t0, "entries=" + lpRoot.entries.length)
            }
        })
    }

    function beginClose() {
        if (closing || !visible) return
        blurCloseTimer.stop()
        cancelItemDrag()
        if (ctxMenu.opened) ctxMenu.close()
        exitEditMode()
        if (folderVisible) closeFolder(false)
        closing = true
        stageOpen = false
        closeHideTimer.restart()
    }

    function cancelItemDrag() {
        mergeHoverTimer.stop()
        edgeFlipTimer.stop()
        dragOutTimer.stop()
        itemDragging = false
        itemDragInFolder = false
        itemDragIdx = -1
        mergeTargetIdx = -1
        pendingMergeIdx = -1
        edgeFlipDir = 0
    }

    function stepGrid(idx, total, c, r, dx, dy) {
        var sz = c * r
        var pg = Math.floor(idx / sz)
        var inPg = idx % sz
        var col = (inPg % c) + dx
        var row = Math.floor(inPg / c) + dy
        var next
        if (col < 0) next = pg > 0 ? (pg - 1) * sz + row * c + (c - 1) : idx
        else if (col >= c) next = (pg + 1) * sz + row * c
        else if (row < 0 || row >= r) next = idx
        else next = pg * sz + row * c + col
        if (next >= total) next = (dx > 0 && Math.floor(next / sz) > pg) ? total - 1 : idx
        return Math.max(0, Math.min(total - 1, next))
    }

    function activateGridIndex(idx) {
        if (idx < 0 || idx >= entries.length) return
        var entry = entries[idx]
        if (entry.isFolder) {
            openFolder(entry.id)
        } else {
            launchpadController.launchApp(entry.path || entry.target)
        }
    }

    function computeMainCellAt(wx, wy) {
        var vx = wx - viewport.x
        var vy = wy - viewport.y
        var col = Math.max(0, Math.min(cols - 1, Math.floor((vx - padX) / cellW)))
        var row = Math.max(0, Math.min(rows - 1, Math.floor((vy - padY) / cellH)))
        var idx = Math.min(entries.length - 1, currentPage * pageSize + row * cols + col)
        var cx = viewport.x + padX + (col + 0.5) * cellW
        var cy = viewport.y + padY + (row + 0.5) * cellH - labelSize * 0.6
        var overCenter = Math.abs(wx - cx) < iconSize * 0.34 && Math.abs(wy - cy) < iconSize * 0.34
        return { idx: idx, overCenter: overCenter }
    }

    function computeFolderCellAt(wx, wy) {
        var pt = folderViewport.mapFromItem(rootContainer, wx, wy)
        var col = Math.max(0, Math.min(fcols - 1, Math.floor(pt.x / fcellW)))
        var row = Math.max(0, Math.min(activeFolderRows - 1, Math.floor(pt.y / fcellH)))
        var idx = Math.min(activeFolderApps.length - 1, folderPage * activeFolderPageSize + row * fcols + col)
        return { idx: idx }
    }

    function handleItemDragMove(wx, wy) {
        if (!itemDragging) return
        itemDragGhostX = wx - itemDragOffX
        itemDragGhostY = wy - itemDragOffY

        if (itemDragInFolder) {
            var ptl = folderPanel.mapToItem(rootContainer, 0, 0)
            var out = wx < ptl.x - 24 || wx > ptl.x + folderPanel.width + 24
                      || wy < ptl.y - 24 || wy > ptl.y + folderPanel.height + 24
            if (out) {
                if (!dragOutTimer.running) dragOutTimer.start()
                return
            } else {
                dragOutTimer.stop()
            }
            var fdir = wx < ptl.x + 36 ? -1 : (wx > ptl.x + folderPanel.width - 36 ? 1 : 0)
            if (fdir !== edgeFlipDir) {
                edgeFlipDir = fdir
                if (fdir !== 0) edgeFlipTimer.restart()
                else edgeFlipTimer.stop()
            }
            return
        }

        // 主网格贴边翻页
        var dir = wx < 36 ? -1 : (wx > width - 36 ? 1 : 0)
        if (dir !== edgeFlipDir) {
            edgeFlipDir = dir
            if (dir !== 0) edgeFlipTimer.restart()
            else edgeFlipTimer.stop()
        }
        if (dir !== 0) {
            if (mergeHoverTimer.running) mergeHoverTimer.stop()
            if (pendingMergeIdx !== -1) pendingMergeIdx = -1
            if (mergeTargetIdx !== -1) mergeTargetIdx = -1
            return
        }

        var hit = computeMainCellAt(wx, wy)
        var dragEntry = (itemDragIdx >= 0 && itemDragIdx < entries.length) ? entries[itemDragIdx] : null
        var canMerge = dragEntry && !dragEntry.isFolder && hit.idx >= 0 && hit.idx !== itemDragIdx
        if (canMerge && hit.overCenter) {
            if (pendingMergeIdx !== hit.idx && mergeTargetIdx !== hit.idx) {
                if (mergeTargetIdx !== -1) mergeTargetIdx = -1
                pendingMergeIdx = hit.idx
                mergeHoverTimer.restart()
            }
        } else {
            if (mergeHoverTimer.running) mergeHoverTimer.stop()
            if (pendingMergeIdx !== -1) pendingMergeIdx = -1
            if (mergeTargetIdx !== -1) mergeTargetIdx = -1
        }
    }

    function finishItemDrag(wx, wy) {
        if (!itemDragging) return
        var inFolder = itemDragInFolder
        var fromIdx = itemDragIdx
        var mTarget = mergeTargetIdx
        cancelItemDrag()

        if (inFolder) {
            if (!openFolderId) return
            var fhit = computeFolderCellAt(wx, wy)
            if (fhit.idx >= 0 && fhit.idx !== fromIdx) {
                launchpadController.moveFolderItem(openFolderId, fromIdx, fhit.idx)
            }
            return
        }

        if (mTarget >= 0 && mTarget !== fromIdx) {
            launchpadController.mergeGridItems(fromIdx, mTarget)
            return
        }
        var hit = computeMainCellAt(wx, wy)
        if (hit.idx >= 0 && hit.idx !== fromIdx) {
            launchpadController.moveGridItem(fromIdx, hit.idx)
        }
    }

    function openContextMenu(kind, targetObj, gx, gy) {
        ctxKind = kind
        ctxTarget = targetObj
        ctxMenu.popup(gx, gy)
    }

    onEntriesChanged: {
        if (currentPage >= totalPages) currentPage = Math.max(0, totalPages - 1)
        if (kbdIdx >= entries.length) kbdIdx = entries.length - 1
        if (openFolderId && !activeFolderEntry) {
            closeFolder(true)
        }
    }

    onActiveChanged: {
        if (!active && visible && !closing && !ctxMenu.opened && !launchpadController.pickingFiles) {
            blurCloseTimer.restart()
        } else if (active) {
            blurCloseTimer.stop()
        }
    }

    Connections {
        target: launchpadController
        function onOpenRequested() { lpRoot.beginOpen() }
        function onCloseRequested() { lpRoot.beginClose() }
        function onToastMessage(msg) { lpRoot.showToast(msg) }
        function onPickingFilesChanged() {
            if (!launchpadController.pickingFiles && lpRoot.visible && !lpRoot.closing) {
                lpRoot.raise()
                lpRoot.requestActivate()
                keyScope.forceActiveFocus()
            }
        }
    }

    Timer {
        id: closeHideTimer
        interval: 210
        onTriggered: {
            lpRoot.visible = false
            lpRoot.closing = false
            lpRoot.closeFolder(true)
            launchpadController.notifyClosed()
        }
    }

    Timer {
        id: blurCloseTimer
        interval: 240
        onTriggered: {
            if (!lpRoot.active && lpRoot.visible && !lpRoot.closing && !ctxMenu.opened && !launchpadController.pickingFiles) {
                lpRoot.beginClose()
            }
        }
    }

    Timer {
        id: folderCloseTimer
        interval: 230
        onTriggered: {
            lpRoot.folderVisible = false
            lpRoot.openFolderId = ""
            lpRoot.folderKbdIdx = -1
        }
    }

    Timer {
        id: toastTimer
        interval: 1600
        onTriggered: lpRoot.toastVisible = false
    }

    Timer {
        id: mergeHoverTimer
        interval: 380
        onTriggered: {
            if (lpRoot.itemDragging && !lpRoot.itemDragInFolder && lpRoot.pendingMergeIdx >= 0) {
                lpRoot.mergeTargetIdx = lpRoot.pendingMergeIdx
            }
        }
    }

    Timer {
        id: edgeFlipTimer
        interval: 600
        onTriggered: {
            if (!lpRoot.itemDragging || lpRoot.edgeFlipDir === 0) return
            if (lpRoot.itemDragInFolder) {
                lpRoot.goToFolderPage(lpRoot.folderPage + lpRoot.edgeFlipDir)
            } else {
                lpRoot.goToPage(lpRoot.currentPage + lpRoot.edgeFlipDir)
            }
            lpRoot.edgeFlipDir = 0
        }
    }

    Timer {
        id: dragOutTimer
        interval: 260
        onTriggered: {
            if (!lpRoot.itemDragging || !lpRoot.itemDragInFolder) return
            var fid = lpRoot.openFolderId
            var idx = lpRoot.itemDragIdx
            lpRoot.cancelItemDrag()
            lpRoot.closeFolder(false)
            launchpadController.dragOutOfFolder(fid, idx, -1)
        }
    }

    // 搜索输入防抖（45ms），避免连续快速打字每键都重建整页网格
    Timer {
        id: searchDebounceTimer
        interval: 45
        onTriggered: {
            launchpadController.searchQuery = searchInput.text
            lpRoot.currentPage = 0
            lpRoot.kbdIdx = searchInput.text.trim().length > 0 ? 0 : -1
        }
    }

    // 滚轮翻页冷却锁（与原版 wheelLock 380ms / 450ms 一致）
    property bool wheelLocked: false
    Timer {
        id: wheelUnlockTimer
        interval: 360
        onTriggered: lpRoot.wheelLocked = false
    }

    FocusScope {
        id: keyScope
        anchors.fill: parent
        focus: true

        Keys.onPressed: function(event) {
            // 文件夹打开时的键盘交互
            if (lpRoot.folderVisible) {
                if (event.key === Qt.Key_Escape) {
                    event.accepted = true
                    lpRoot.closeFolder(false)
                    return
                }
                if (event.key === Qt.Key_Left || event.key === Qt.Key_Right
                    || event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                    event.accepted = true
                    var fdx = event.key === Qt.Key_Left ? -1 : (event.key === Qt.Key_Right ? 1 : 0)
                    var fdy = event.key === Qt.Key_Up ? -1 : (event.key === Qt.Key_Down ? 1 : 0)
                    if (event.modifiers & Qt.ControlModifier) {
                        if (fdx !== 0) lpRoot.goToFolderPage(lpRoot.folderPage + fdx)
                    } else if (lpRoot.activeFolderApps.length > 0) {
                        lpRoot.folderKbdIdx = lpRoot.folderKbdIdx < 0
                            ? lpRoot.folderPage * lpRoot.activeFolderPageSize
                            : lpRoot.stepGrid(lpRoot.folderKbdIdx, lpRoot.activeFolderApps.length,
                                              lpRoot.fcols, lpRoot.activeFolderRows, fdx, fdy)
                        lpRoot.goToFolderPage(Math.floor(lpRoot.folderKbdIdx / lpRoot.activeFolderPageSize))
                    }
                    return
                }
                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    event.accepted = true
                    if (lpRoot.folderKbdIdx >= 0 && lpRoot.folderKbdIdx < lpRoot.activeFolderApps.length) {
                        var fa = lpRoot.activeFolderApps[lpRoot.folderKbdIdx]
                        launchpadController.launchApp(fa.path || fa.target)
                    }
                    return
                }
                if (event.key === Qt.Key_Tab) {
                    event.accepted = true
                    return
                }
                // 直接打字：收起文件夹，交给搜索框
                if (!(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                    && event.text && event.text.length === 1 && event.text.charCodeAt(0) >= 32) {
                    lpRoot.closeFolder(false)
                    searchInput.forceActiveFocus()
                }
                return
            }

            if (event.key === Qt.Key_Escape) {
                event.accepted = true
                if (lpRoot.editMode) {
                    lpRoot.exitEditMode()
                } else if (searchInput.text.length > 0) {
                    searchInput.text = ""
                    launchpadController.searchQuery = ""
                    lpRoot.kbdIdx = -1
                } else {
                    lpRoot.beginClose()
                }
                return
            }
            if (event.key === Qt.Key_Left || event.key === Qt.Key_Right
                || event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                event.accepted = true
                var dx = event.key === Qt.Key_Left ? -1 : (event.key === Qt.Key_Right ? 1 : 0)
                var dy = event.key === Qt.Key_Up ? -1 : (event.key === Qt.Key_Down ? 1 : 0)
                if (event.modifiers & Qt.ControlModifier) {
                    if (dx !== 0) lpRoot.goToPage(lpRoot.currentPage + dx)
                } else if (lpRoot.kbdIdx >= 0 || dy !== 0) {
                    if (lpRoot.entries.length > 0) {
                        lpRoot.kbdIdx = lpRoot.kbdIdx < 0
                            ? lpRoot.currentPage * lpRoot.pageSize
                            : lpRoot.stepGrid(lpRoot.kbdIdx, lpRoot.entries.length,
                                              lpRoot.cols, lpRoot.rows, dx, dy)
                        var p = Math.floor(lpRoot.kbdIdx / lpRoot.pageSize)
                        if (p !== lpRoot.currentPage) lpRoot.goToPage(p)
                    }
                } else if (dx !== 0) {
                    lpRoot.goToPage(lpRoot.currentPage + dx)
                }
                return
            }
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                event.accepted = true
                var pick = lpRoot.kbdIdx >= 0 ? lpRoot.kbdIdx : (searchInput.text.trim().length > 0 ? 0 : -1)
                lpRoot.activateGridIndex(pick)
                return
            }
            if (event.key === Qt.Key_Tab) {
                event.accepted = true
                return
            }
            // macOS：在启动台任意处直接打字立即搜索
            if (!searchInput.activeFocus
                && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                && event.text && event.text.length === 1 && event.text.charCodeAt(0) >= 32) {
                searchInput.forceActiveFocus()
                searchInput.insert(searchInput.cursorPosition, event.text)
                event.accepted = true
            }
        }

        Item {
            id: rootContainer
            anchors.fill: parent

            // ---------- 背景：重度模糊壁纸 + 智能压暗 + 四周暗角 ----------
            Item {
                id: veil
                anchors.fill: parent
                // 将 4 层全屏背景缓存为单张 GPU 纹理，拖动翻页/拖图标时消除每帧 4x 全屏 overdraw
                layer.enabled: lpRoot.visible
                opacity: lpRoot.stageOpen ? 1.0 : 0.0
                Behavior on opacity {
                    NumberAnimation {
                        duration: lpRoot.closing ? 200 : 240
                        easing.type: Easing.InOutQuad
                    }
                }

                // 无壁纸时的深灰兜底渐变
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#3b3e47" }
                        GradientStop { position: 0.52; color: "#272930" }
                        GradientStop { position: 1.0; color: "#15161a" }
                    }
                }

                Image {
                    anchors.fill: parent
                    visible: wallpaperBlur.available
                    source: wallpaperBlur.imageUrl
                    fillMode: Image.PreserveAspectCrop
                    smooth: true
                }

                // 动态压暗层（亮壁纸压得更深，确保白字清晰）
                Rectangle {
                    anchors.fill: parent
                    color: Qt.rgba(0, 0, 0, lpRoot.wallDimAlpha)
                }

                // 顶部/底部轻微压暗渐变（1:1 复刻 .lp-veil::after）
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.14) }
                        GradientStop { position: 0.22; color: "transparent" }
                        GradientStop { position: 0.78; color: "transparent" }
                        GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.18) }
                    }
                }
            }

            // 全局滚轮翻页（主网格 & 文件夹共用）
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) {
                    if (ctxMenu.opened) ctxMenu.close()
                    var pages = lpRoot.folderVisible ? lpRoot.activeFolderPages : lpRoot.totalPages
                    if (pages <= 1 || lpRoot.wheelLocked) return
                    var dx = event.pixelDelta.x !== 0 ? event.pixelDelta.x : event.angleDelta.x
                    var dy = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y
                    var delta = Math.abs(dx) > Math.abs(dy) ? -dx : -dy
                    if (Math.abs(delta) < 10) return
                    var step = delta > 0 ? 1 : -1
                    if (lpRoot.folderVisible) lpRoot.goToFolderPage(lpRoot.folderPage + step)
                    else lpRoot.goToPage(lpRoot.currentPage + step)
                    lpRoot.wheelLocked = true
                    wheelUnlockTimer.restart()
                }
            }

            // ---------- 拖入文件添加应用（支持直接从桌面/资源管理器拖入 .exe / .lnk / .url） ----------
            DropArea {
                id: lpDropArea
                anchors.fill: parent
                z: 150
                onDropped: function(drop) {
                    if (!drop.hasUrls) return
                    var list = []
                    for (var i = 0; i < drop.urls.length; ++i) {
                        list.push(drop.urls[i].toString())
                    }
                    var msg = launchpadController.addDroppedUrls(list)
                    if (msg) lpRoot.showToast(msg)
                }
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: 18
                radius: 22
                visible: lpDropArea.containsDrag
                color: Qt.rgba(10 / 255, 132 / 255, 1.0, 0.12)
                border.width: 2
                border.color: Qt.rgba(1, 1, 1, 0.55)
                z: 145

                Rectangle {
                    anchors.centerIn: parent
                    width: dropHintText.implicitWidth + 36
                    height: 40
                    radius: 20
                    color: Qt.rgba(30 / 255, 32 / 255, 38 / 255, 0.88)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.24)
                    Text {
                        id: dropHintText
                        anchors.centerIn: parent
                        text: "松开鼠标即可添加到启动台"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 14
                        font.weight: Font.Medium
                        color: "#ffffff"
                    }
                }
            }

            // ---------- 顶部：搜索框 + 添加按钮（已移除分组栏） ----------
            Item {
                id: stage
                anchors.fill: parent
                opacity: lpRoot.stageOpen ? (lpRoot.folderOpenAnim ? 0.38 : 1.0) : 0.0
                scale: lpRoot.stageOpen
                       ? (lpRoot.folderOpenAnim ? 0.97 : 1.0)
                       : (lpRoot.closing ? 1.06 : 1.08)

                Behavior on opacity {
                    NumberAnimation {
                        duration: lpRoot.closing ? 160 : 240
                        easing.type: Easing.OutCubic
                    }
                }
                Behavior on scale {
                    NumberAnimation {
                        duration: lpRoot.closing ? 200 : 340
                        easing.type: lpRoot.closing ? Easing.InQuad : Easing.OutCubic
                    }
                }

                // 空白处点击收起 / 拖动翻页 / 右键背景菜单
                MouseArea {
                    id: stageBgMouse
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    property real pressX: 0
                    property real lastX: 0
                    property double lastTime: 0
                    property real velocity: 0
                    property bool moved: false
                    property bool suppressClick: false

                    onPressed: function(mouse) {
                        if (ctxMenu.opened || (Date.now() - lpRoot.ctxMenuClosedAt < 250)) {
                            suppressClick = true
                            if (ctxMenu.opened) ctxMenu.close()
                            return
                        }
                        suppressClick = false
                        if (mouse.button === Qt.RightButton) {
                            lpRoot.openContextMenu("bg", null, mouse.x, mouse.y)
                            return
                        }
                        if (lpRoot.folderVisible) return
                        pressX = mouse.x
                        lastX = mouse.x
                        lastTime = Date.now()
                        velocity = 0
                        moved = false
                    }

                    onPositionChanged: function(mouse) {
                        if (suppressClick || !(mouse.buttons & Qt.LeftButton) || lpRoot.folderVisible || lpRoot.itemDragging) return
                        var dx = mouse.x - pressX
                        if (!lpRoot.pageDragging && Math.abs(dx) > 6) {
                            lpRoot.pageDragging = true
                            moved = true
                        }
                        if (!lpRoot.pageDragging) return
                        var now = Date.now()
                        velocity = (mouse.x - lastX) / Math.max(1, now - lastTime)
                        lastX = mouse.x
                        lastTime = now
                        var atEdge = (lpRoot.currentPage === 0 && dx > 0)
                                     || (lpRoot.currentPage === lpRoot.totalPages - 1 && dx < 0)
                        lpRoot.pageDragOffset = atEdge ? dx / 3.0 : dx
                    }

                    onReleased: function(mouse) {
                        if (mouse.button !== Qt.LeftButton) return
                        if (suppressClick) {
                            suppressClick = false
                            return
                        }
                        if (lpRoot.pageDragging) {
                            var dx = mouse.x - pressX
                            lpRoot.pageDragging = false
                            if (dx < -viewport.width * 0.18 || velocity < -0.5) {
                                lpRoot.goToPage(lpRoot.currentPage + 1)
                            } else if (dx > viewport.width * 0.18 || velocity > 0.5) {
                                lpRoot.goToPage(lpRoot.currentPage - 1)
                            } else {
                                lpRoot.pageDragOffset = 0
                            }
                            return
                        }
                        if (!moved) {
                            if (lpRoot.editMode) {
                                lpRoot.exitEditMode()
                            } else {
                                lpRoot.beginClose()
                            }
                        }
                    }
                }

                // ---------- 顶部：搜索框 + 添加按钮 ----------
                Row {
                    id: topArea
                    anchors.top: parent.top
                    anchors.topMargin: Math.max(26, Math.round(lpRoot.height * 0.042))
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    z: 10

                    // 搜索胶囊
                    Rectangle {
                        id: searchWrap
                        width: 252
                        height: 30
                        radius: 15
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: searchInput.activeFocus ? Qt.rgba(1, 1, 1, 0.24) : Qt.rgba(1, 1, 1, 0.20) }
                            GradientStop { position: 1.0; color: searchInput.activeFocus ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.13) }
                        }
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.24)

                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 6

                            // 放大镜图标
                            Canvas {
                                width: 13
                                height: 13
                                anchors.verticalCenter: parent.verticalCenter
                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    ctx.strokeStyle = "rgba(255,255,255,0.82)"
                                    ctx.lineWidth = 1.6
                                    ctx.lineCap = "round"
                                    ctx.beginPath()
                                    ctx.arc(5.5, 5.5, 3.8, 0, Math.PI * 2)
                                    ctx.stroke()
                                    ctx.beginPath()
                                    ctx.moveTo(8.5, 8.5)
                                    ctx.lineTo(11.6, 11.6)
                                    ctx.stroke()
                                }
                            }

                            Item {
                                width: searchWrap.width - 42
                                height: 26
                                anchors.verticalCenter: parent.verticalCenter

                                Text {
                                    anchors.fill: parent
                                    verticalAlignment: Text.AlignVCenter
                                    text: "搜索（支持拼音/首字母）"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 13
                                    color: Qt.rgba(1, 1, 1, 0.66)
                                    visible: searchInput.text.length === 0
                                }

                                TextInput {
                                    id: searchInput
                                    anchors.fill: parent
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: "#ffffff"
                                    selectionColor: "#0a84ff"
                                    selectedTextColor: "#ffffff"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 13
                                    clip: true
                                    onTextEdited: {
                                        if (text.trim().length > 0) lpRoot.exitEditMode()
                                        if (lpRoot.folderVisible) lpRoot.closeFolder(false)
                                        searchDebounceTimer.restart()
                                    }
                                }
                            }
                        }
                    }

                    // 添加应用圆形毛玻璃按钮
                    Rectangle {
                        id: addAppBtn
                        width: 30
                        height: 30
                        radius: 15
                        color: addBtnMouse.pressed
                               ? Qt.rgba(1, 1, 1, 0.30)
                               : (addBtnMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.24) : Qt.rgba(1, 1, 1, 0.14))
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.24)
                        Behavior on color { ColorAnimation { duration: 120 } }

                        Text {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -1
                            text: "+"
                            font.family: "Segoe UI"
                            font.pixelSize: 18
                            font.weight: Font.Medium
                            color: "#ffffff"
                        }

                        MouseArea {
                            id: addBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: launchpadController.pickAndAddApps(lpRoot)
                        }
                    }
                }

                // ---------- 7×5 分页网格视口 ----------
                Item {
                    id: viewport
                    anchors.top: topArea.bottom
                    anchors.topMargin: 8
                    anchors.bottom: footerArea.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    clip: true

                    // 空状态引导卡片（未添加应用） / 搜索无结果提示
                    Text {
                        anchors.centerIn: parent
                        visible: lpRoot.entries.length === 0 && launchpadController.totalAppCount > 0
                        text: "无结果"
                        font.family: "Microsoft YaHei UI"
                        font.pixelSize: 17
                        font.weight: Font.Medium
                        color: Qt.rgba(1, 1, 1, 0.74)
                    }

                    Rectangle {
                        anchors.centerIn: parent
                        visible: launchpadController.totalAppCount === 0
                        width: 340
                        height: 176
                        radius: 22
                        color: Qt.rgba(38 / 255, 40 / 255, 48 / 255, 0.62)
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.20)
                        z: 5

                        Column {
                            anchors.centerIn: parent
                            spacing: 12

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "启动台还是空的"
                                font.family: "Microsoft YaHei UI"
                                font.pixelSize: 18
                                font.weight: Font.DemiBold
                                color: "#ffffff"
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "直接拖入桌面快捷方式 / .exe，或点击下方添加"
                                font.family: "Microsoft YaHei UI"
                                font.pixelSize: 12
                                color: Qt.rgba(1, 1, 1, 0.72)
                            }

                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 126
                                height: 34
                                radius: 17
                                color: emptyAddMouse.pressed ? "#0066cc" : (emptyAddMouse.containsMouse ? "#1a8cff" : "#0a84ff")

                                Text {
                                    anchors.centerIn: parent
                                    text: "添加应用…"
                                    font.family: "Microsoft YaHei UI"
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    color: "#ffffff"
                                }

                                MouseArea {
                                    id: emptyAddMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: launchpadController.pickAndAddApps(lpRoot)
                                }
                            }
                        }
                    }

                    Item {
                        id: track
                        height: parent.height
                        width: Math.max(1, lpRoot.totalPages) * viewport.width
                        x: -lpRoot.currentPage * viewport.width + lpRoot.pageDragOffset

                        Behavior on x {
                            enabled: !lpRoot.pageDragging
                            NumberAnimation {
                                duration: 440
                                easing.type: Easing.OutCubic
                            }
                        }

                        Repeater {
                            model: lpRoot.totalPages
                            delegate: Item {
                                required property int index
                                readonly property int pageIdx: index
                                x: pageIdx * viewport.width
                                y: 0
                                width: viewport.width
                                height: viewport.height

                                readonly property int startIdx: pageIdx * lpRoot.pageSize
                                readonly property int pageCount: Math.max(0, Math.min(lpRoot.pageSize, lpRoot.entries.length - startIdx))
                                // 仅实例化当前页及左右相邻页，且隐藏时保持常驻避免每次打开重建
                                readonly property bool pageLive: Math.abs(pageIdx - lpRoot.currentPage) <= 1

                                Repeater {
                                    model: pageLive ? pageCount : 0
                                    delegate: Item {
                                        id: cardRoot
                                        required property int index
                                        readonly property int globalIdx: startIdx + index
                                        readonly property var entry: lpRoot.entries[globalIdx]
                                        readonly property bool isFolder: entry ? Boolean(entry.isFolder) : false
                                        readonly property int col: index % lpRoot.cols
                                        readonly property int row: Math.floor(index / lpRoot.cols)
                                        readonly property bool isDragSource: lpRoot.itemDragging && !lpRoot.itemDragInFolder && lpRoot.itemDragIdx === globalIdx
                                        readonly property bool isMergeTarget: lpRoot.itemDragging && !lpRoot.itemDragInFolder && lpRoot.mergeTargetIdx === globalIdx

                                        x: lpRoot.padX + col * lpRoot.cellW
                                        y: lpRoot.padY + row * lpRoot.cellH
                                        width: lpRoot.cellW
                                        height: lpRoot.cellH
                                        opacity: isDragSource ? 0.0 : 1.0

                                        // 键盘选中毛玻璃高亮底
                                        Rectangle {
                                            anchors.centerIn: cardCol
                                            width: lpRoot.iconSize * 1.34
                                            height: cardCol.implicitHeight + lpRoot.iconSize * 0.24
                                            radius: lpRoot.iconSize * 0.22
                                            visible: lpRoot.kbdIdx === cardRoot.globalIdx
                                            color: Qt.rgba(1, 1, 1, 0.21)
                                            border.width: 1
                                            border.color: Qt.rgba(1, 1, 1, 0.20)
                                        }

                                        Column {
                                            id: cardCol
                                            anchors.centerIn: parent
                                            width: lpRoot.iconSize * 1.32
                                            spacing: Math.round(lpRoot.iconSize * 0.09)

                                            // 图标容器（编辑模式抖动 + 合并放大）
                                            Item {
                                                id: iconBox
                                                width: lpRoot.iconSize
                                                height: lpRoot.iconSize
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                scale: cardRoot.isMergeTarget ? 1.16 : 1.0
                                                Behavior on scale {
                                                    NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                                                }

                                                SequentialAnimation on rotation {
                                                    running: lpRoot.editMode && !cardRoot.isMergeTarget
                                                             && (pageIdx === lpRoot.currentPage || lpRoot.pageDragging)
                                                    loops: Animation.Infinite
                                                    onRunningChanged: if (!running) iconBox.rotation = 0
                                                    NumberAnimation {
                                                        from: -1.5
                                                        to: 1.5
                                                        duration: 135 + (cardRoot.index % 3) * 14
                                                        easing.type: Easing.InOutSine
                                                    }
                                                    NumberAnimation {
                                                        from: 1.5
                                                        to: -1.5
                                                        duration: 135 + (cardRoot.index % 3) * 14
                                                        easing.type: Easing.InOutSine
                                                    }
                                                }

                                                // 合并提示发光外框
                                                Rectangle {
                                                    anchors.fill: parent
                                                    anchors.margins: parent.width * 0.04
                                                    radius: width * 0.24
                                                    visible: cardRoot.isMergeTarget
                                                    color: Qt.rgba(1, 1, 1, 0.26)
                                                    border.width: 1
                                                    border.color: Qt.rgba(1, 1, 1, 0.42)
                                                    z: 10
                                                }

                                                // 普通应用图标
                                                Item {
                                                    anchors.fill: parent
                                                    visible: !cardRoot.isFolder

                                                    // 加载前首字母占位圆角方块
                                                    Rectangle {
                                                        anchors.fill: parent
                                                        anchors.margins: parent.width * 0.09
                                                        radius: width * 0.225
                                                        visible: appImg.status !== Image.Ready
                                                        gradient: Gradient {
                                                            GradientStop { position: 0.0; color: "#a1a1aa" }
                                                            GradientStop { position: 1.0; color: "#74747c" }
                                                        }
                                                        Text {
                                                            anchors.centerIn: parent
                                                            text: cardRoot.entry ? (cardRoot.entry.initial || "?") : "?"
                                                            font.family: "Microsoft YaHei UI"
                                                            font.pixelSize: Math.round(lpRoot.iconSize * 0.32)
                                                            font.weight: Font.DemiBold
                                                            color: "#ffffff"
                                                        }
                                                    }

                                                    Image {
                                                        id: appImg
                                                        anchors.fill: parent
                                                        source: (!cardRoot.isFolder && cardRoot.entry) ? (cardRoot.entry.iconUrl || "") : ""
                                                        asynchronous: true
                                                        fillMode: Image.PreserveAspectFit
                                                        smooth: true
                                                        sourceSize: Qt.size(160, 160)
                                                        opacity: cardMouse.pressed && !lpRoot.editMode ? 0.72 : 1.0
                                                    }
                                                }

                                                // 文件夹 3×3 预览磁贴
                                                Rectangle {
                                                    anchors.fill: parent
                                                    anchors.margins: parent.width * 0.09
                                                    radius: width * 0.225
                                                    visible: cardRoot.isFolder
                                                    gradient: Gradient {
                                                        GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.30) }
                                                        GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.20) }
                                                    }
                                                    border.width: 1
                                                    border.color: Qt.rgba(1, 1, 1, 0.28)
                                                    opacity: cardMouse.pressed && !lpRoot.editMode ? 0.78 : 1.0

                                                    Grid {
                                                        anchors.fill: parent
                                                        anchors.margins: parent.width * 0.12
                                                        columns: 3
                                                        rows: 3
                                                        spacing: Math.max(2, Math.round(parent.width * 0.06))

                                                        Repeater {
                                                            model: cardRoot.isFolder ? 9 : 0
                                                            delegate: Item {
                                                                required property int index
                                                                readonly property var miniApp: (cardRoot.entry && cardRoot.entry.apps && index < cardRoot.entry.apps.length)
                                                                                               ? cardRoot.entry.apps[index] : null
                                                                width: (parent.width - parent.spacing * 2) / 3
                                                                height: (parent.height - parent.spacing * 2) / 3

                                                                Image {
                                                                    anchors.fill: parent
                                                                    visible: miniApp !== null
                                                                    source: miniApp ? (miniApp.iconUrl || "") : ""
                                                                    asynchronous: true
                                                                    fillMode: Image.PreserveAspectFit
                                                                    smooth: true
                                                                    sourceSize: Qt.size(48, 48)
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }

                                            // 图标下方名称（带深色文字阴影）
                                            Item {
                                                width: parent.width
                                                height: Math.round(lpRoot.labelSize * 1.45)

                                                Text {
                                                    anchors.fill: parent
                                                    anchors.topMargin: 1
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                    elide: Text.ElideRight
                                                    text: cardRoot.entry ? (cardRoot.entry.name || "") : ""
                                                    font.family: "Microsoft YaHei UI"
                                                    font.pixelSize: lpRoot.labelSize
                                                    font.weight: Font.Medium
                                                    color: Qt.rgba(0, 0, 0, 0.62)
                                                }
                                                Text {
                                                    anchors.fill: parent
                                                    horizontalAlignment: Text.AlignHCenter
                                                    verticalAlignment: Text.AlignVCenter
                                                    elide: Text.ElideRight
                                                    text: cardRoot.entry ? (cardRoot.entry.name || "") : ""
                                                    font.family: "Microsoft YaHei UI"
                                                    font.pixelSize: lpRoot.labelSize
                                                    font.weight: Font.Medium
                                                    color: "#ffffff"
                                                }
                                            }
                                        }

                                        // 卡片交互：左键打开/长按进编辑/编辑模式拖拽排序合并/右键菜单
                                        Timer {
                                            id: longPressTimer
                                            interval: 550
                                            onTriggered: {
                                                if (cardMouse.pressed && launchpadController.canEdit) {
                                                    lpRoot.enterEditMode()
                                                    cardMouse.longPressFired = true
                                                }
                                            }
                                        }

                                        MouseArea {
                                            id: cardMouse
                                            anchors.fill: cardCol
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                                            property real downX: 0
                                            property real downY: 0
                                            property real downRootX: 0
                                            property real downRootY: 0
                                            property bool longPressFired: false
                                            property bool draggingPage: false
                                            property real lastPageX: 0
                                            property double lastPageT: 0
                                            property real pageVel: 0

                                            onPressed: function(mouse) {
                                                if (mouse.button === Qt.RightButton) {
                                                    var gp = cardMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                    lpRoot.openContextMenu(cardRoot.isFolder ? "folder" : "app", cardRoot.entry, gp.x, gp.y)
                                                    return
                                                }
                                                downX = mouse.x
                                                downY = mouse.y
                                                longPressFired = false
                                                draggingPage = false
                                                var gp0 = cardMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                downRootX = gp0.x
                                                downRootY = gp0.y
                                                lastPageX = gp0.x
                                                lastPageT = Date.now()
                                                pageVel = 0
                                                if (!lpRoot.editMode && launchpadController.canEdit) {
                                                    longPressTimer.restart()
                                                }
                                            }

                                            onPositionChanged: function(mouse) {
                                                if (!(mouse.buttons & Qt.LeftButton)) return
                                                var gp = cardMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                if (lpRoot.itemDragging) {
                                                    lpRoot.handleItemDragMove(gp.x, gp.y)
                                                    return
                                                }
                                                // 已进入水平翻页拖动后，直接基于按下时的固定窗口坐标计算位移（避免 track 移动导致局部坐标震荡与死区丢帧）
                                                if (draggingPage) {
                                                    var dxNow = gp.x - downRootX
                                                    var nowT = Date.now()
                                                    pageVel = (gp.x - lastPageX) / Math.max(1, nowT - lastPageT)
                                                    lastPageX = gp.x
                                                    lastPageT = nowT
                                                    var atEdgeNow = (lpRoot.currentPage === 0 && dxNow > 0)
                                                                    || (lpRoot.currentPage === lpRoot.totalPages - 1 && dxNow < 0)
                                                    lpRoot.pageDragOffset = atEdgeNow ? dxNow / 3.0 : dxNow
                                                    return
                                                }
                                                var dist = Math.hypot(gp.x - downRootX, gp.y - downRootY)
                                                if (dist <= 6) return
                                                longPressTimer.stop()

                                                if (lpRoot.editMode && launchpadController.canEdit) {
                                                    var iconOrigin = iconBox.mapToItem(rootContainer, 0, 0)
                                                    lpRoot.itemDragging = true
                                                    lpRoot.itemDragInFolder = false
                                                    lpRoot.itemDragIdx = cardRoot.globalIdx
                                                    lpRoot.itemDragName = cardRoot.entry ? (cardRoot.entry.name || "") : ""
                                                    lpRoot.itemDragIconUrl = (!cardRoot.isFolder && cardRoot.entry) ? (cardRoot.entry.iconUrl || "") : ""
                                                    lpRoot.itemDragInitial = cardRoot.entry ? (cardRoot.entry.initial || "?") : "?"
                                                    lpRoot.itemDragOffX = gp.x - iconOrigin.x
                                                    lpRoot.itemDragOffY = gp.y - iconOrigin.y
                                                    lpRoot.handleItemDragMove(gp.x, gp.y)
                                                } else {
                                                    // 非编辑模式水平拖动：平滑翻页
                                                    draggingPage = true
                                                    lpRoot.pageDragging = true
                                                    var dx = gp.x - downRootX
                                                    var now = Date.now()
                                                    pageVel = (gp.x - lastPageX) / Math.max(1, now - lastPageT)
                                                    lastPageX = gp.x
                                                    lastPageT = now
                                                    var atEdge = (lpRoot.currentPage === 0 && dx > 0)
                                                                 || (lpRoot.currentPage === lpRoot.totalPages - 1 && dx < 0)
                                                    lpRoot.pageDragOffset = atEdge ? dx / 3.0 : dx
                                                }
                                            }

                                            onReleased: function(mouse) {
                                                longPressTimer.stop()
                                                if (mouse.button !== Qt.LeftButton) return
                                                var gp = cardMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                if (lpRoot.itemDragging) {
                                                    lpRoot.finishItemDrag(gp.x, gp.y)
                                                    return
                                                }
                                                if (draggingPage) {
                                                    var dx = gp.x - downRootX
                                                    draggingPage = false
                                                    lpRoot.pageDragging = false
                                                    if (dx < -viewport.width * 0.18 || pageVel < -0.5) lpRoot.goToPage(lpRoot.currentPage + 1)
                                                    else if (dx > viewport.width * 0.18 || pageVel > 0.5) lpRoot.goToPage(lpRoot.currentPage - 1)
                                                    else lpRoot.pageDragOffset = 0
                                                    return
                                                }
                                                if (longPressFired) return
                                                if (cardRoot.isFolder) {
                                                    lpRoot.openFolder(cardRoot.entry.id)
                                                } else if (!lpRoot.editMode) {
                                                    launchpadController.launchApp(cardRoot.entry.path || cardRoot.entry.target)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ---------- 底部页码圆点 ----------
                Item {
                    id: footerArea
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: Math.max(64, Math.round(lpRoot.height * 0.085))

                    Row {
                        anchors.top: parent.top
                        anchors.topMargin: 10
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 3
                        visible: lpRoot.totalPages > 1

                        Repeater {
                            model: lpRoot.totalPages
                            delegate: Item {
                                required property int index
                                width: 20
                                height: 20
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 8
                                    height: 8
                                    radius: 4
                                    color: index === lpRoot.currentPage
                                           ? "#ffffff"
                                           : (dotMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(1, 1, 1, 0.34))
                                    Behavior on color { ColorAnimation { duration: 180 } }
                                }
                                MouseArea {
                                    id: dotMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: lpRoot.goToPage(index)
                                }
                            }
                        }
                    }
                }
            }

            // ---------- 打开的文件夹遮罩面板 ----------
            Item {
                id: folderOverlay
                anchors.fill: parent
                visible: lpRoot.folderVisible
                opacity: lpRoot.folderOpenAnim ? 1.0 : 0.0
                z: 30
                Behavior on opacity {
                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (ctxMenu.opened || (Date.now() - lpRoot.ctxMenuClosedAt < 250)) {
                            if (ctxMenu.opened) ctxMenu.close()
                            return
                        }
                        lpRoot.closeFolder(false)
                    }
                }

                Column {
                    id: folderBox
                    anchors.centerIn: parent
                    spacing: Math.round(lpRoot.iconSize * 0.24)
                    scale: lpRoot.folderOpenAnim ? 1.0 : 0.35
                    Behavior on scale {
                        NumberAnimation {
                            duration: lpRoot.folderOpenAnim ? 300 : 210
                            easing.type: lpRoot.folderOpenAnim ? Easing.OutCubic : Easing.InQuad
                        }
                    }

                    // 文件夹标题（编辑模式下可直接点击改名）
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.max(120, folderTitleInput.implicitWidth + 28)
                        height: Math.round(Math.max(32, lpRoot.iconSize * 0.44))
                        radius: 10
                        color: (lpRoot.editMode && launchpadController.canEdit)
                               ? (folderTitleInput.activeFocus ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(1, 1, 1, 0.12))
                               : "transparent"

                        TextInput {
                            id: folderTitleInput
                            anchors.centerIn: parent
                            text: lpRoot.activeFolderEntry ? lpRoot.activeFolderEntry.name : ""
                            readOnly: !(lpRoot.editMode && launchpadController.canEdit)
                            color: "#ffffff"
                            font.family: "Microsoft YaHei UI"
                            font.pixelSize: Math.max(22, Math.min(34, Math.round(lpRoot.iconSize * 0.34)))
                            font.weight: Font.DemiBold
                            horizontalAlignment: TextInput.AlignHCenter
                            selectByMouse: !readOnly
                            onEditingFinished: {
                                if (lpRoot.activeFolderEntry && text.trim().length > 0) {
                                    launchpadController.renameFolder(lpRoot.activeFolderEntry.id, text.trim())
                                }
                                keyScope.forceActiveFocus()
                            }
                            Keys.onEscapePressed: {
                                text = lpRoot.activeFolderEntry ? lpRoot.activeFolderEntry.name : ""
                                keyScope.forceActiveFocus()
                            }
                        }
                    }

                    // 文件夹毛玻璃面板
                    Rectangle {
                        id: folderPanel
                        width: lpRoot.fcols * lpRoot.fcellW + Math.round(lpRoot.iconSize * 0.56)
                        height: lpRoot.activeFolderRows * lpRoot.fcellH + Math.round(lpRoot.iconSize * 0.72)
                        radius: Math.round(lpRoot.iconSize * 0.44)
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Qt.rgba(56 / 255, 58 / 255, 68 / 255, 0.82) }
                            GradientStop { position: 1.0; color: Qt.rgba(36 / 255, 38 / 255, 46 / 255, 0.78) }
                        }
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.22)

                        MouseArea {
                            anchors.fill: parent
                            onClicked: { /* 阻止穿透到外部关闭 */ }
                        }

                        Item {
                            id: folderViewport
                            anchors.top: parent.top
                            anchors.topMargin: Math.round(lpRoot.iconSize * 0.28)
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: lpRoot.fcols * lpRoot.fcellW
                            height: lpRoot.activeFolderRows * lpRoot.fcellH
                            clip: true

                            Item {
                                id: folderTrack
                                height: parent.height
                                width: Math.max(1, lpRoot.activeFolderPages) * folderViewport.width
                                x: -lpRoot.folderPage * folderViewport.width
                                Behavior on x {
                                    NumberAnimation { duration: 400; easing.type: Easing.OutCubic }
                                }

                                Repeater {
                                    model: lpRoot.activeFolderPages
                                    delegate: Item {
                                        required property int index
                                        readonly property int fpIdx: index
                                        x: fpIdx * folderViewport.width
                                        width: folderViewport.width
                                        height: folderViewport.height

                                        readonly property int fStart: fpIdx * lpRoot.activeFolderPageSize
                                        readonly property int fCount: Math.max(0, Math.min(lpRoot.activeFolderPageSize, lpRoot.activeFolderApps.length - fStart))

                                        Repeater {
                                            model: fCount
                                            delegate: Item {
                                                id: fCard
                                                required property int index
                                                readonly property int globalFIdx: fStart + index
                                                readonly property var fApp: lpRoot.activeFolderApps[globalFIdx]
                                                readonly property int fc: index % lpRoot.fcols
                                                readonly property int fr: Math.floor(index / lpRoot.fcols)
                                                readonly property bool isDragSrc: lpRoot.itemDragging && lpRoot.itemDragInFolder && lpRoot.itemDragIdx === globalFIdx

                                                x: fc * lpRoot.fcellW
                                                y: fr * lpRoot.fcellH
                                                width: lpRoot.fcellW
                                                height: lpRoot.fcellH
                                                opacity: isDragSrc ? 0.0 : 1.0

                                                Rectangle {
                                                    anchors.centerIn: fCol
                                                    width: lpRoot.iconSize * 1.32
                                                    height: fCol.implicitHeight + lpRoot.iconSize * 0.22
                                                    radius: lpRoot.iconSize * 0.22
                                                    visible: lpRoot.folderKbdIdx === fCard.globalFIdx
                                                    color: Qt.rgba(1, 1, 1, 0.21)
                                                    border.width: 1
                                                    border.color: Qt.rgba(1, 1, 1, 0.20)
                                                }

                                                Column {
                                                    id: fCol
                                                    anchors.centerIn: parent
                                                    width: lpRoot.iconSize * 1.32
                                                    spacing: Math.round(lpRoot.iconSize * 0.09)

                                                    Item {
                                                        id: fIconBox
                                                        width: lpRoot.iconSize
                                                        height: lpRoot.iconSize
                                                        anchors.horizontalCenter: parent.horizontalCenter

                                                        SequentialAnimation on rotation {
                                                            running: lpRoot.editMode
                                                            loops: Animation.Infinite
                                                            onRunningChanged: if (!running) fIconBox.rotation = 0
                                                            NumberAnimation { from: -1.5; to: 1.5; duration: 140; easing.type: Easing.InOutSine }
                                                            NumberAnimation { from: 1.5; to: -1.5; duration: 140; easing.type: Easing.InOutSine }
                                                        }

                                                        Image {
                                                            anchors.fill: parent
                                                            source: fCard.fApp ? (fCard.fApp.iconUrl || "") : ""
                                                            asynchronous: true
                                                            fillMode: Image.PreserveAspectFit
                                                            smooth: true
                                                            sourceSize: Qt.size(160, 160)
                                                            opacity: fMouse.pressed && !lpRoot.editMode ? 0.72 : 1.0
                                                        }
                                                    }

                                                    Text {
                                                        width: parent.width
                                                        horizontalAlignment: Text.AlignHCenter
                                                        elide: Text.ElideRight
                                                        text: fCard.fApp ? (fCard.fApp.name || "") : ""
                                                        font.family: "Microsoft YaHei UI"
                                                        font.pixelSize: lpRoot.labelSize
                                                        font.weight: Font.Medium
                                                        color: "#ffffff"
                                                    }
                                                }

                                                Timer {
                                                    id: fLongPress
                                                    interval: 550
                                                    onTriggered: {
                                                        if (fMouse.pressed && launchpadController.canEdit) {
                                                            lpRoot.enterEditMode()
                                                            fMouse.longFired = true
                                                        }
                                                    }
                                                }

                                                MouseArea {
                                                    id: fMouse
                                                    anchors.fill: fCol
                                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                    property real dx0: 0
                                                    property real dy0: 0
                                                    property bool longFired: false

                                                    onPressed: function(mouse) {
                                                        if (mouse.button === Qt.RightButton) {
                                                            var gp = fMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                            lpRoot.openContextMenu("app", fCard.fApp, gp.x, gp.y)
                                                            return
                                                        }
                                                        dx0 = mouse.x
                                                        dy0 = mouse.y
                                                        longFired = false
                                                        if (!lpRoot.editMode && launchpadController.canEdit) {
                                                            fLongPress.restart()
                                                        }
                                                    }
                                                    onPositionChanged: function(mouse) {
                                                        if (!(mouse.buttons & Qt.LeftButton)) return
                                                        var gp = fMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                        if (lpRoot.itemDragging) {
                                                            lpRoot.handleItemDragMove(gp.x, gp.y)
                                                            return
                                                        }
                                                        if (Math.hypot(mouse.x - dx0, mouse.y - dy0) <= 6) return
                                                        fLongPress.stop()
                                                        if (lpRoot.editMode && launchpadController.canEdit) {
                                                            var io = fIconBox.mapToItem(rootContainer, 0, 0)
                                                            lpRoot.itemDragging = true
                                                            lpRoot.itemDragInFolder = true
                                                            lpRoot.itemDragIdx = fCard.globalFIdx
                                                            lpRoot.itemDragName = fCard.fApp ? (fCard.fApp.name || "") : ""
                                                            lpRoot.itemDragIconUrl = fCard.fApp ? (fCard.fApp.iconUrl || "") : ""
                                                            lpRoot.itemDragInitial = fCard.fApp ? (fCard.fApp.initial || "?") : "?"
                                                            lpRoot.itemDragOffX = gp.x - io.x
                                                            lpRoot.itemDragOffY = gp.y - io.y
                                                            lpRoot.handleItemDragMove(gp.x, gp.y)
                                                        }
                                                    }
                                                    onReleased: function(mouse) {
                                                        fLongPress.stop()
                                                        if (mouse.button !== Qt.LeftButton) return
                                                        var gp = fMouse.mapToItem(rootContainer, mouse.x, mouse.y)
                                                        if (lpRoot.itemDragging) {
                                                            lpRoot.finishItemDrag(gp.x, gp.y)
                                                            return
                                                        }
                                                        if (longFired || lpRoot.editMode) return
                                                        if (fCard.fApp) {
                                                            launchpadController.launchApp(fCard.fApp.path || fCard.fApp.target)
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // 文件夹内页码圆点
                        Row {
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 10
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 3
                            visible: lpRoot.activeFolderPages > 1

                            Repeater {
                                model: lpRoot.activeFolderPages
                                delegate: Item {
                                    required property int index
                                    width: 18
                                    height: 18
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 7
                                        height: 7
                                        radius: 3.5
                                        color: index === lpRoot.folderPage ? "#ffffff" : Qt.rgba(1, 1, 1, 0.34)
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: lpRoot.goToFolderPage(index)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ---------- 编辑模式拖动图标悬浮残影 ----------
            Item {
                visible: lpRoot.itemDragging
                x: lpRoot.itemDragGhostX
                y: lpRoot.itemDragGhostY
                width: lpRoot.iconSize
                height: lpRoot.iconSize
                scale: 1.12
                z: 120

                Image {
                    anchors.fill: parent
                    visible: lpRoot.itemDragIconUrl.length > 0
                    source: lpRoot.itemDragIconUrl
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: parent.width * 0.09
                    radius: width * 0.225
                    visible: lpRoot.itemDragIconUrl.length === 0
                    color: Qt.rgba(1, 1, 1, 0.28)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.34)
                }
            }

            // ---------- 顶部浮动 Toast 胶囊 ----------
            Rectangle {
                id: toastPill
                anchors.horizontalCenter: parent.horizontalCenter
                y: lpRoot.toastVisible ? Math.max(80, lpRoot.height * 0.11) : Math.max(74, lpRoot.height * 0.11 - 6)
                width: toastLabel.implicitWidth + 28
                height: 30
                radius: 15
                color: Qt.rgba(40 / 255, 40 / 255, 46 / 255, 0.92)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.18)
                opacity: lpRoot.toastVisible ? 1.0 : 0.0
                z: 140
                Behavior on opacity { NumberAnimation { duration: 160 } }
                Behavior on y { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

                Text {
                    id: toastLabel
                    anchors.centerIn: parent
                    text: lpRoot.toastText
                    font.family: "Microsoft YaHei UI"
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: "#ffffff"
                }
            }

            // ---------- 统一 macOS 右键上下文菜单 ----------
            GlassMenu {
                id: ctxMenu
                modal: true
                dim: false
                Overlay.modal: Item {}
                onClosed: {
                    lpRoot.ctxMenuClosedAt = Date.now()
                    keyScope.forceActiveFocus()
                }

                GlassMenuItem {
                    visible: lpRoot.ctxKind === "app" || lpRoot.ctxKind === "folder"
                    text: "打开"
                    onTriggered: {
                        if (lpRoot.ctxKind === "folder" && lpRoot.ctxTarget) {
                            lpRoot.openFolder(lpRoot.ctxTarget.id)
                        } else if (lpRoot.ctxTarget) {
                            launchpadController.launchApp(lpRoot.ctxTarget.path || lpRoot.ctxTarget.target)
                        }
                    }
                }

                GlassMenuSeparator {
                    visible: lpRoot.ctxKind === "app"
                }

                GlassMenuItem {
                    visible: lpRoot.ctxKind === "app"
                    text: (lpRoot.ctxTarget && lpRoot.ctxTarget.isPinned) ? "✓ 在程序坞中保留" : "在程序坞中保留"
                    onTriggered: {
                        if (!lpRoot.ctxTarget) return
                        var msg = launchpadController.togglePinToDock(
                            lpRoot.ctxTarget.name,
                            lpRoot.ctxTarget.path || "",
                            lpRoot.ctxTarget.target || "")
                        lpRoot.showToast(msg)
                    }
                }

                GlassMenuItem {
                    visible: lpRoot.ctxKind === "app" && lpRoot.ctxTarget && lpRoot.ctxTarget.canReveal
                    text: "在资源管理器中显示"
                    onTriggered: {
                        if (!lpRoot.ctxTarget) return
                        launchpadController.revealInExplorer(lpRoot.ctxTarget.path || lpRoot.ctxTarget.target)
                    }
                }

                GlassMenuSeparator {
                    visible: (lpRoot.ctxKind === "app" || lpRoot.ctxKind === "folder")
                             && launchpadController.canEdit && lpRoot.entries.length > 0
                }

                GlassMenuItem {
                    visible: launchpadController.canEdit && lpRoot.entries.length > 0
                    text: lpRoot.editMode ? "完成编辑" : "编辑启动台"
                    onTriggered: {
                        if (lpRoot.editMode) lpRoot.exitEditMode()
                        else lpRoot.enterEditMode()
                    }
                }

                GlassMenuSeparator {
                    visible: lpRoot.ctxKind === "app"
                }

                GlassMenuItem {
                    visible: lpRoot.ctxKind === "app"
                    text: "从启动台移除"
                    danger: true
                    onTriggered: {
                        if (!lpRoot.ctxTarget) return
                        var nm = lpRoot.ctxTarget.name || ""
                        launchpadController.removeApp(lpRoot.ctxTarget.id)
                        lpRoot.showToast("已从启动台移除「" + nm + "」")
                    }
                }

                GlassMenuSeparator {
                    visible: lpRoot.ctxKind === "bg" && launchpadController.canEdit && lpRoot.entries.length > 0
                }

                GlassMenuItem {
                    visible: lpRoot.ctxKind === "bg"
                    text: "添加应用…"
                    onTriggered: launchpadController.pickAndAddApps(lpRoot)
                }
            }
        }
    }
}
