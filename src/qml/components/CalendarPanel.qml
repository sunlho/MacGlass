import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: calRoot

    property bool formOpen: false
    property bool formIsEdit: false
    property string formId: ""
    property string formTitle: ""
    property string formLocation: ""
    property string formDate: ""
    property bool formAllDay: false
    property string formStart: ""
    property string formEnd: ""
    property int formRemind: 10
    property string formRepeat: "none"
    property string formColor: "#0a84ff"
    property string confirmDeleteId: ""
    property double lastWheelMs: 0

    readonly property var evColors: ["#0a84ff", "#30d158", "#ff9f0a", "#ff453a", "#bf5af2", "#ff375f", "#64d2ff", "#ffd60a"]
    readonly property var remindOpts: [
        { val: -1,   label: "不提醒" },
        { val: 0,    label: "日程开始时" },
        { val: 5,    label: "提前 5 分钟" },
        { val: 10,   label: "提前 10 分钟" },
        { val: 15,   label: "提前 15 分钟" },
        { val: 30,   label: "提前 30 分钟" },
        { val: 60,   label: "提前 1 小时" },
        { val: 1440, label: "提前 1 天" }
    ]
    readonly property var repeatOpts: [
        { val: "none",     label: "不重复" },
        { val: "daily",    label: "每天" },
        { val: "weekdays", label: "工作日" },
        { val: "weekly",   label: "每周" },
        { val: "monthly",  label: "每月" },
        { val: "yearly",   label: "每年" }
    ]

    function ensureLoaded() {
        calendarService.refreshNow()
    }

    function resetTransient() {
        formOpen = false
        confirmDeleteId = ""
        remindSel.open = false
        repeatSel.open = false
    }

    function openNewForm() {
        formIsEdit = false
        formId = ""
        formTitle = ""
        formLocation = ""
        formDate = calendarService.selectedDate
        formAllDay = false
        formStart = calendarService.defaultStartTime()
        formEnd = calendarService.defaultEndTime()
        formRemind = 10
        formRepeat = "none"
        formColor = "#0a84ff"
        confirmDeleteId = ""
        remindSel.open = false
        repeatSel.open = false
        titleInput.text = ""
        locationInput.text = ""
        dateInput.text = formDate
        startInput.text = formStart
        endInput.text = formEnd
        formOpen = true
        focusTitleTimer.restart()
    }

    function openEditForm(ev) {
        formIsEdit = true
        formId = ev.id || ""
        formTitle = ev.title || ""
        formLocation = ev.location || ""
        formDate = ev.date || calendarService.selectedDate
        formAllDay = !!ev.allDay
        formStart = ev.start || calendarService.defaultStartTime()
        formEnd = ev.end || ""
        formRemind = ev.remind !== undefined ? ev.remind : -1
        formRepeat = ev.repeat || "none"
        formColor = ev.color || "#0a84ff"
        confirmDeleteId = ""
        remindSel.open = false
        repeatSel.open = false
        titleInput.text = formTitle
        locationInput.text = formLocation
        dateInput.text = formDate
        startInput.text = formStart
        endInput.text = formEnd
        formOpen = true
        focusTitleTimer.restart()
    }

    function submitForm() {
        if (titleInput.text.trim().length === 0) {
            titleInput.forceActiveFocus()
            return
        }
        var ok = calendarService.saveEvent(
            formId,
            titleInput.text,
            locationInput.text,
            dateInput.text,
            formAllDay,
            startInput.text,
            endInput.text,
            formRemind,
            formRepeat,
            formColor
        )
        if (ok) {
            formOpen = false
        }
    }

    function remindIndexOf(val) {
        for (var i = 0; i < remindOpts.length; ++i) {
            if (remindOpts[i].val === val) return i
        }
        return 0
    }

    function repeatIndexOf(val) {
        for (var i = 0; i < repeatOpts.length; ++i) {
            if (repeatOpts[i].val === val) return i
        }
        return 0
    }

    Timer {
        id: focusTitleTimer
        interval: 30
        repeat: false
        onTriggered: titleInput.forceActiveFocus()
    }

    // 统一深色输入框样式
    component CalTextInput: Rectangle {
        id: inBox
        property alias text: innerInput.text
        property string placeholder: ""
        signal submitted()

        function forceActiveFocus() {
            innerInput.forceActiveFocus()
        }

        implicitHeight: 26
        radius: 7
        color: innerInput.activeFocus ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(1, 1, 1, 0.08)
        border.width: innerInput.activeFocus ? 1 : 0
        border.color: "#0A84FF"

        TextInput {
            id: innerInput
            anchors.fill: parent
            anchors.leftMargin: 9
            anchors.rightMargin: 9
            verticalAlignment: TextInput.AlignVCenter
            color: "#FFFFFF"
            selectionColor: "#0A84FF"
            selectedTextColor: "#FFFFFF"
            font.pixelSize: 12
            clip: true
            Keys.onReturnPressed: inBox.submitted()
            Keys.onEnterPressed: inBox.submitted()

            Text {
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
                text: inBox.placeholder
                color: Qt.rgba(1, 1, 1, 0.36)
                font.pixelSize: 12
                visible: !innerInput.text && !innerInput.activeFocus
            }
        }
    }

    // 纯 QML 内联下拉选择框（不弹出独立 Popup 窗口，避免触发 MenuBarWindow 失焦收起，且无 ComboBox textRole 警告）
    component CalSelect: Item {
        id: sel
        property var options: []
        property int selectedIndex: 0
        property bool open: false
        signal picked(int idx)

        implicitHeight: 26
        z: open ? 60 : 1

        Rectangle {
            anchors.fill: parent
            radius: 7
            color: selHover.containsMouse || sel.open ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(1, 1, 1, 0.08)
            border.width: sel.open ? 1 : 0
            border.color: "#0A84FF"

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 8
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                text: (sel.selectedIndex >= 0 && sel.selectedIndex < sel.options.length)
                      ? sel.options[sel.selectedIndex].label
                      : ""
                color: "#FFFFFF"
                font.pixelSize: 12
                elide: Text.ElideRight
            }

            Text {
                anchors.right: parent.right
                anchors.rightMargin: 7
                anchors.verticalCenter: parent.verticalCenter
                text: sel.open ? "▴" : "▾"
                color: Qt.rgba(1, 1, 1, 0.55)
                font.pixelSize: 10
            }

            MouseArea {
                id: selHover
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: sel.open = !sel.open
            }
        }

        Rectangle {
            visible: sel.open
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.bottom
            anchors.topMargin: 3
            z: 80
            radius: 9
            color: "#2C2C2E"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.14)
            height: Math.min(180, dropCol.implicitHeight + 8)
            clip: true

            Flickable {
                anchors.fill: parent
                anchors.margins: 4
                contentHeight: dropCol.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Column {
                    id: dropCol
                    width: parent.width
                    spacing: 1

                    Repeater {
                        model: sel.options
                        delegate: Rectangle {
                            width: dropCol.width
                            height: 24
                            radius: 6
                            color: optM.containsMouse
                                   ? "#0A84FF"
                                   : (index === sel.selectedIndex ? Qt.rgba(1, 1, 1, 0.10) : "transparent")

                            Text {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.label
                                color: "#FFFFFF"
                                font.pixelSize: 12
                                font.weight: index === sel.selectedIndex ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }

                            MouseArea {
                                id: optM
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    sel.open = false
                                    sel.picked(index)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- 1:1 原版双栏布局（左 372px 月历 + 右当日日程/表单） ----
    RowLayout {
        anchors.fill: parent
        spacing: 10

        // 左栏：月历 (.hub-card.cal-left)
        Rectangle {
            Layout.preferredWidth: 372
            Layout.fillHeight: true
            radius: 18
            bottomLeftRadius: 26
            color: Qt.rgba(1, 1, 1, 0.065)

            // 滚轮翻月（带 180ms 节流防止触控板连跳）
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) {
                    if (Math.abs(event.angleDelta.y) < 20) return
                    var now = Date.now()
                    if (now - calRoot.lastWheelMs < 180) return
                    calRoot.lastWheelMs = now
                    if (event.angleDelta.y < 0) {
                        calendarService.nextMonth()
                    } else {
                        calendarService.prevMonth()
                    }
                }
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: 12
                anchors.bottomMargin: 10
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 4

                // 顶部年月 + 农历月 + 导航按钮 (.cal-head)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 4
                    spacing: 6

                    RowLayout {
                        spacing: 0
                        Text {
                            text: calendarService.viewYear + "年"
                            color: Qt.rgba(1, 1, 1, 0.92)
                            font.pixelSize: 19
                            font.weight: Font.Bold
                            Layout.alignment: Qt.AlignBaseline
                        }
                        Text {
                            text: calendarService.viewMonth + "月"
                            color: "#FF453A"
                            font.pixelSize: 19
                            font.weight: Font.Bold
                            Layout.alignment: Qt.AlignBaseline
                        }
                    }

                    Text {
                        text: calendarService.monthLunarSubtitle
                        color: Qt.rgba(1, 1, 1, 0.58)
                        font.pixelSize: 12
                        Layout.alignment: Qt.AlignBaseline
                    }

                    Item { Layout.fillWidth: true }

                    // 上一月
                    Rectangle {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        radius: 7
                        color: prevM.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "‹"
                            color: prevM.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.65)
                            font.pixelSize: 16
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            id: prevM
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: calendarService.prevMonth()
                        }
                    }

                    // 今天
                    Rectangle {
                        Layout.preferredHeight: 22
                        Layout.preferredWidth: todayLbl.implicitWidth + 16
                        radius: 7
                        color: todayM.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                        Text {
                            id: todayLbl
                            anchors.centerIn: parent
                            text: "今天"
                            color: todayM.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.65)
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            id: todayM
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                calRoot.resetTransient()
                                calendarService.goToday()
                            }
                        }
                    }

                    // 下一月
                    Rectangle {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        radius: 7
                        color: nextM.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "›"
                            color: nextM.containsMouse ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.65)
                            font.pixelSize: 16
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            id: nextM
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: calendarService.nextMonth()
                        }
                    }
                }

                // 星期头 (.cal-week)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Repeater {
                        model: ["一", "二", "三", "四", "五", "六", "日"]
                        delegate: Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: modelData
                            color: index >= 5 ? Qt.rgba(1, 1, 1, 0.28) : Qt.rgba(1, 1, 1, 0.40)
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                    }
                }

                // 7x6 日期网格 (.cal-grid)
                GridLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: 7
                    rowSpacing: 2
                    columnSpacing: 2

                    Repeater {
                        model: calendarService.monthCells
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: 10
                            opacity: modelData.isOtherMonth ? 0.28 : 1.0
                            color: modelData.isSelected
                                   ? (modelData.isToday ? Qt.rgba(1.0, 0.27, 0.23, 0.18) : Qt.rgba(1, 1, 1, 0.14))
                                   : (cellMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.07) : "transparent")

                            Behavior on color { ColorAnimation { duration: 120 } }

                            Column {
                                anchors.centerIn: parent
                                spacing: 2

                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 26
                                    height: 26
                                    radius: 13
                                    color: modelData.isToday ? "#FF453A" : "transparent"

                                    Text {
                                        anchors.centerIn: parent
                                        renderType: Text.QtRendering
                                        font.family: "Inter"
                                        text: String(modelData.day)
                                        color: modelData.isToday
                                               ? "#FFFFFF"
                                               : (modelData.isWeekend ? Qt.rgba(1, 1, 1, 0.62) : Qt.rgba(1, 1, 1, 0.94))
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 46
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                    text: modelData.label || ""
                                    font.pixelSize: 11
                                    color: {
                                        var k = modelData.labelKind
                                        if (k === "major") return "#FF453A"
                                        if (k === "fest") return "#FF9F0A"
                                        if (k === "term") return "#40C8E0"
                                        if (k === "month") return Qt.rgba(1, 1, 1, 0.70)
                                        return Qt.rgba(1, 1, 1, 0.50)
                                    }
                                }

                                // 底部固定预留 5px 日程圆点槽位，确保有无日程的日期行完全齐平
                                Item {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 20
                                    height: 5

                                    Row {
                                        visible: (modelData.dotCount || 0) > 0
                                        anchors.centerIn: parent
                                        spacing: 2

                                        Repeater {
                                            model: modelData.dotCount || 0
                                            delegate: Rectangle {
                                                width: 4
                                                height: 4
                                                radius: 2
                                                color: "#0A84FF"
                                            }
                                        }
                                    }
                                }
                            }

                            MouseArea {
                                id: cellMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    calRoot.formOpen = false
                                    calRoot.confirmDeleteId = ""
                                    calendarService.selectDate(modelData.ymd)
                                }
                                onDoubleClicked: {
                                    calendarService.selectDate(modelData.ymd)
                                    calRoot.openNewForm()
                                }
                            }
                        }
                    }
                }
            }
        }

        // 右栏：当日日程列表 / 新建编辑表单 (.hub-card.cal-right)
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 18
            bottomRightRadius: 26
            color: Qt.rgba(1, 1, 1, 0.065)

            // ---- 视图 A：当日日程列表 ----
            ColumnLayout {
                visible: !calRoot.formOpen
                anchors.fill: parent
                anchors.topMargin: 12
                anchors.bottomMargin: 12
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8

                // 顶部日期标题 + 农历节日 + 新建按钮
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        RowLayout {
                            spacing: 5
                            Text {
                                text: calendarService.dayTitle
                                color: "#FFFFFF"
                                font.pixelSize: 15
                                font.weight: Font.Bold
                                Layout.alignment: Qt.AlignBaseline
                            }
                            Text {
                                text: "· " + calendarService.dayRelativeText
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                Layout.alignment: Qt.AlignBaseline
                            }
                            Item { Layout.fillWidth: true }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: calendarService.dayLunarSubtitle
                            color: Qt.rgba(1, 1, 1, 0.58)
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    // + 日程 按钮 (.hb.blue)
                    Rectangle {
                        Layout.preferredHeight: 24
                        Layout.preferredWidth: addRow.implicitWidth + 18
                        radius: 7
                        color: addBtnM.containsMouse ? "#2B95FF" : "#0A84FF"

                        Row {
                            id: addRow
                            anchors.centerIn: parent
                            spacing: 3
                            Text {
                                text: "+"
                                color: "#FFFFFF"
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: "日程"
                                color: "#FFFFFF"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        MouseArea {
                            id: addBtnM
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: calRoot.openNewForm()
                        }
                    }
                }

                // 空态提示
                Item {
                    visible: calendarService.dayEvents.length === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Column {
                        anchors.centerIn: parent
                        spacing: 4

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "这一天没有安排"
                            color: Qt.rgba(1, 1, 1, 0.42)
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "双击日期或点「+ 日程」新建"
                            color: Qt.rgba(1, 1, 1, 0.30)
                            font.pixelSize: 11
                        }
                    }
                }

                // 日程滚动列表
                ListView {
                    visible: calendarService.dayEvents.length > 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 4
                    boundsBehavior: Flickable.StopAtBounds
                    model: calendarService.dayEvents

                    delegate: Column {
                        width: ListView.view.width
                        spacing: 4

                        Rectangle {
                            id: evCard
                            width: parent.width
                            implicitHeight: Math.max(46, evInner.implicitHeight + 14)
                            radius: 10
                            opacity: modelData.isPast ? 0.55 : 1.0
                            color: modelData.isNow
                                   ? Qt.rgba(1.0, 0.27, 0.23, 0.14)
                                   : (evHover.hovered ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(1, 1, 1, 0.045))

                            HoverHandler {
                                id: evHover
                            }

                            // 左侧 3px 彩色色条
                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.topMargin: 7
                                anchors.bottomMargin: 7
                                width: 3
                                radius: 2
                                color: modelData.color || "#0A84FF"
                            }

                            MouseArea {
                                anchors.fill: parent
                                anchors.rightMargin: 28
                                cursorShape: Qt.PointingHandCursor
                                onClicked: calRoot.openEditForm(modelData)
                            }

                            RowLayout {
                                id: evInner
                                anchors.fill: parent
                                anchors.topMargin: 7
                                anchors.bottomMargin: 7
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                spacing: 9

                                // 时间列
                                Column {
                                    Layout.preferredWidth: 44
                                    Layout.alignment: Qt.AlignTop
                                    spacing: 1

                                    Text {
                                        text: modelData.allDay ? "全天" : (modelData.start || "")
                                        color: Qt.rgba(1, 1, 1, 0.92)
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                    }
                                    Text {
                                        visible: !modelData.allDay && (modelData.end || "").length > 0
                                        text: modelData.end || ""
                                        color: Qt.rgba(1, 1, 1, 0.55)
                                        font.pixelSize: 11
                                    }
                                }

                                // 标题与元信息
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.title || ""
                                        color: "#FFFFFF"
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }

                                    Row {
                                        visible: (modelData.location || "").length > 0
                                                 || (modelData.repeatText || "").length > 0
                                                 || (modelData.remindText || "").length > 0
                                        spacing: 8

                                        Text {
                                            visible: (modelData.location || "").length > 0
                                            text: modelData.location || ""
                                            color: Qt.rgba(1, 1, 1, 0.58)
                                            font.pixelSize: 11
                                        }
                                        Text {
                                            visible: (modelData.repeatText || "").length > 0
                                            text: "↻ " + (modelData.repeatText || "")
                                            color: Qt.rgba(1, 1, 1, 0.58)
                                            font.pixelSize: 11
                                        }
                                        Text {
                                            visible: (modelData.remindText || "").length > 0
                                            text: "提醒：" + (modelData.remindText || "")
                                            color: Qt.rgba(1, 1, 1, 0.58)
                                            font.pixelSize: 11
                                        }
                                    }
                                }

                                // 悬停删除按钮
                                Rectangle {
                                    Layout.preferredWidth: 22
                                    Layout.preferredHeight: 22
                                    radius: 6
                                    opacity: evHover.hovered || delM.containsMouse ? 1.0 : 0.0
                                    color: delM.containsMouse ? Qt.rgba(1, 0.27, 0.23, 0.22) : "transparent"

                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        color: delM.containsMouse ? "#FF453A" : Qt.rgba(1, 1, 1, 0.60)
                                        font.pixelSize: 14
                                    }

                                    MouseArea {
                                        id: delM
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (modelData.isRepeating) {
                                                calRoot.confirmDeleteId = (calRoot.confirmDeleteId === modelData.id) ? "" : modelData.id
                                            } else {
                                                calendarService.deleteEvent(modelData.id, false)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // 重复日程删除确认条
                        Row {
                            visible: calRoot.confirmDeleteId === modelData.id
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            spacing: 6

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "删除重复日程："
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 11
                            }

                            Rectangle {
                                height: 22
                                width: oneLbl.implicitWidth + 14
                                radius: 6
                                color: oneM.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.10)
                                Text { id: oneLbl; anchors.centerIn: parent; text: "仅这一次"; color: "#FFFFFF"; font.pixelSize: 11 }
                                MouseArea {
                                    id: oneM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        calRoot.confirmDeleteId = ""
                                        calendarService.deleteEvent(modelData.id, true)
                                    }
                                }
                            }

                            Rectangle {
                                height: 22
                                width: allLbl.implicitWidth + 14
                                radius: 6
                                color: allM.containsMouse ? Qt.rgba(1, 0.27, 0.23, 0.25) : Qt.rgba(1, 1, 1, 0.10)
                                Text { id: allLbl; anchors.centerIn: parent; text: "所有"; color: "#FF453A"; font.pixelSize: 11 }
                                MouseArea {
                                    id: allM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        calRoot.confirmDeleteId = ""
                                        calendarService.deleteEvent(modelData.id, false)
                                    }
                                }
                            }

                            Rectangle {
                                height: 22
                                width: cancelDelLbl.implicitWidth + 12
                                radius: 6
                                color: cancelDelM.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                                Text { id: cancelDelLbl; anchors.centerIn: parent; text: "取消"; color: Qt.rgba(1, 1, 1, 0.65); font.pixelSize: 11 }
                                MouseArea {
                                    id: cancelDelM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: calRoot.confirmDeleteId = ""
                                }
                            }
                        }
                    }
                }
            }

            // ---- 视图 B：新建 / 编辑日程表单 ----
            ColumnLayout {
                visible: calRoot.formOpen
                anchors.fill: parent
                anchors.topMargin: 12
                anchors.bottomMargin: 12
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8

                Text {
                    text: calRoot.formIsEdit ? "编辑日程" : "新建日程"
                    color: "#FFFFFF"
                    font.pixelSize: 14
                    font.weight: Font.Bold
                }

                Rectangle {
                    Layout.fillWidth: true
                    radius: 12
                    color: Qt.rgba(1, 1, 1, 0.06)
                    implicitHeight: formCol.implicitHeight + 20

                    ColumnLayout {
                        id: formCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        CalTextInput {
                            id: titleInput
                            Layout.fillWidth: true
                            text: calRoot.formTitle
                            placeholder: "标题"
                            onSubmitted: calRoot.submitForm()
                        }

                        CalTextInput {
                            id: locationInput
                            Layout.fillWidth: true
                            text: calRoot.formLocation
                            placeholder: "地点（可选）"
                            onSubmitted: calRoot.submitForm()
                        }

                        // 日期 + 全天开关
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                text: "日期"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            CalTextInput {
                                id: dateInput
                                Layout.fillWidth: true
                                text: calRoot.formDate
                                placeholder: "YYYY-MM-DD"
                                onSubmitted: calRoot.submitForm()
                            }
                            Text {
                                text: "全天"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            // macOS 风格开关 (.hsw)
                            Rectangle {
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 18
                                radius: 9
                                color: calRoot.formAllDay ? "#30D158" : Qt.rgba(1, 1, 1, 0.18)

                                Behavior on color { ColorAnimation { duration: 160 } }

                                Rectangle {
                                    width: 14
                                    height: 14
                                    radius: 7
                                    y: 2
                                    x: calRoot.formAllDay ? 14 : 2
                                    color: "#FFFFFF"
                                    Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: calRoot.formAllDay = !calRoot.formAllDay
                                }
                            }
                        }

                        // 开始 / 结束时间
                        RowLayout {
                            visible: !calRoot.formAllDay
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                text: "开始"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            CalTextInput {
                                id: startInput
                                Layout.fillWidth: true
                                text: calRoot.formStart
                                placeholder: "09:00"
                                onSubmitted: calRoot.submitForm()
                            }
                            Text {
                                text: "结束"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            CalTextInput {
                                id: endInput
                                Layout.fillWidth: true
                                text: calRoot.formEnd
                                placeholder: "10:00"
                                onSubmitted: calRoot.submitForm()
                            }
                        }

                        // 提醒 + 重复
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            z: (remindSel.open || repeatSel.open) ? 50 : 1

                            Text {
                                text: "提醒"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            CalSelect {
                                id: remindSel
                                Layout.fillWidth: true
                                options: calRoot.remindOpts
                                selectedIndex: calRoot.remindIndexOf(calRoot.formRemind)
                                onOpenChanged: if (open) repeatSel.open = false
                                onPicked: function(idx) {
                                    calRoot.formRemind = calRoot.remindOpts[idx].val
                                }
                            }
                            Text {
                                text: "重复"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            CalSelect {
                                id: repeatSel
                                Layout.fillWidth: true
                                options: calRoot.repeatOpts
                                selectedIndex: calRoot.repeatIndexOf(calRoot.formRepeat)
                                onOpenChanged: if (open) remindSel.open = false
                                onPicked: function(idx) {
                                    calRoot.formRepeat = calRoot.repeatOpts[idx].val
                                }
                            }
                        }

                        // 8 色标签选择器
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                text: "颜色"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 12
                            }
                            Row {
                                spacing: 7
                                Repeater {
                                    model: calRoot.evColors
                                    delegate: Rectangle {
                                        readonly property bool picked: calRoot.formColor.toLowerCase() === modelData.toLowerCase()
                                        width: 16
                                        height: 16
                                        radius: 8
                                        color: modelData
                                        border.width: picked ? 2 : 1
                                        border.color: picked ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.25)

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: calRoot.formColor = modelData
                                        }
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        // 底部操作栏：删除 / 取消 / 保存
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            spacing: 8

                            Rectangle {
                                visible: calRoot.formIsEdit
                                Layout.preferredHeight: 26
                                Layout.preferredWidth: 50
                                radius: 7
                                color: delFormM.containsMouse ? Qt.rgba(1, 0.27, 0.23, 0.22) : Qt.rgba(1, 1, 1, 0.10)
                                Text {
                                    anchors.centerIn: parent
                                    text: "删除"
                                    color: "#FF453A"
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                                MouseArea {
                                    id: delFormM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        var id = calRoot.formId
                                        calRoot.formOpen = false
                                        calendarService.deleteEvent(id, false)
                                    }
                                }
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                Layout.preferredHeight: 26
                                Layout.preferredWidth: 52
                                radius: 7
                                color: cancelFormM.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.10)
                                Text {
                                    anchors.centerIn: parent
                                    text: "取消"
                                    color: "#FFFFFF"
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                                MouseArea {
                                    id: cancelFormM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: calRoot.formOpen = false
                                }
                            }

                            Rectangle {
                                Layout.preferredHeight: 26
                                Layout.preferredWidth: 56
                                radius: 7
                                color: okFormM.containsMouse ? "#2B95FF" : "#0A84FF"
                                Text {
                                    anchors.centerIn: parent
                                    text: calRoot.formIsEdit ? "保存" : "添加"
                                    color: "#FFFFFF"
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                                MouseArea {
                                    id: okFormM
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: calRoot.submitForm()
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }
    }

    // 底部轻量提示条
    Rectangle {
        visible: calendarService.toastText.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        z: 40
        height: 28
        width: calToastLbl.implicitWidth + 24
        radius: 14
        color: Qt.rgba(0.15, 0.15, 0.16, 0.94)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.14)

        Text {
            id: calToastLbl
            anchors.centerIn: parent
            text: calendarService.toastText
            color: "#FFFFFF"
            font.pixelSize: 12
        }
    }
}
