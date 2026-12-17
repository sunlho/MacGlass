import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: wxRoot

    // 供外部切换切入时触发静默刷新
    function ensureLoaded() {
        if (weatherService.hasCity) {
            weatherService.refresh(false)
        }
    }

    // 复用搜索栏组件（空态与数据态共用同一套交互与样式）
    component WeatherSearchBar: Item {
        id: searchWrap
        implicitHeight: 28
        z: 20

        property bool showRefresh: weatherService.hasCity

        function commitSelection(name, admin1, lat, lon) {
            searchDebounce.stop()
            cityInput.text = ""
            cityInput.focus = false
            weatherService.selectCity(name, admin1, lat, lon)
        }

        Timer {
            id: searchDebounce
            interval: 300
            repeat: false
            onTriggered: weatherService.searchCity(cityInput.text)
        }

        RowLayout {
            anchors.fill: parent
            spacing: 6

            // 定位按钮 (.hb)
            Rectangle {
                Layout.preferredHeight: 24
                Layout.preferredWidth: locRow.implicitWidth + 18
                radius: 7
                color: locMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.10)
                opacity: weatherService.locating ? 0.45 : 1.0

                Row {
                    id: locRow
                    anchors.centerIn: parent
                    spacing: 4

                    Image {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 12
                        height: 12
                        source: "image://wxicon/ui/location/ffffff"
                        sourceSize.width: 24
                        sourceSize.height: 24
                        smooth: true
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: weatherService.locating ? "定位中" : "定位"
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: locMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !weatherService.locating
                    cursorShape: Qt.PointingHandCursor
                    onClicked: weatherService.autoLocate()
                }
            }

            // 城市搜索输入框 (.hin)
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                radius: 7
                color: cityInput.activeFocus ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(1, 1, 1, 0.08)
                border.width: cityInput.activeFocus ? 1 : 0
                border.color: "#0A84FF"

                TextInput {
                    id: cityInput
                    anchors.fill: parent
                    anchors.leftMargin: 9
                    anchors.rightMargin: 9
                    verticalAlignment: TextInput.AlignVCenter
                    color: "#FFFFFF"
                    selectionColor: "#0A84FF"
                    selectedTextColor: "#FFFFFF"
                    font.pixelSize: 12
                    clip: true
                    onTextChanged: {
                        if (text.trim().length === 0) {
                            searchDebounce.stop()
                            weatherService.clearSearchResults()
                        } else {
                            searchDebounce.restart()
                        }
                    }
                    Keys.onEscapePressed: {
                        text = ""
                        weatherService.clearSearchResults()
                        focus = false
                    }

                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        text: "搜索城市，例如 杭州"
                        color: Qt.rgba(1, 1, 1, 0.36)
                        font.pixelSize: 12
                        visible: !cityInput.text && !cityInput.activeFocus
                    }
                }
            }

            // 刷新按钮 (.hb.icon.ghost)
            Rectangle {
                visible: searchWrap.showRefresh
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                radius: 7
                color: refMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"

                Image {
                    anchors.centerIn: parent
                    width: 13
                    height: 13
                    source: "image://wxicon/ui/reset/ffffff"
                    sourceSize.width: 26
                    sourceSize.height: 26
                    opacity: refMouse.containsMouse ? 1.0 : 0.65
                    smooth: true

                    RotationAnimation on rotation {
                        from: 0
                        to: 360
                        duration: 900
                        loops: Animation.Infinite
                        running: weatherService.loading
                        alwaysRunToEnd: false
                    }
                }

                MouseArea {
                    id: refMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: weatherService.refresh(true)
                }
            }
        }

        // 城市搜索下拉结果 (.wx-results)
        Rectangle {
            visible: weatherService.searchResults.length > 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.bottom
            anchors.topMargin: 4
            z: 30
            radius: 10
            color: "#2C2C2E"
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.12)
            height: Math.min(220, resCol.implicitHeight + 8)
            clip: true

            Flickable {
                anchors.fill: parent
                anchors.margins: 4
                contentHeight: resCol.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Column {
                    id: resCol
                    width: parent.width
                    spacing: 1

                    Repeater {
                        model: weatherService.searchResults
                        delegate: Rectangle {
                            width: resCol.width
                            height: 28
                            radius: 7
                            color: resItemMouse.containsMouse ? "#0A84FF" : "transparent"

                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 9
                                anchors.rightMargin: 9
                                spacing: 6

                                Text {
                                    text: modelData.name || ""
                                    color: "#FFFFFF"
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }
                                Text {
                                    visible: (modelData.subtitle || "").length > 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.subtitle || ""
                                    color: resItemMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.85) : Qt.rgba(1, 1, 1, 0.58)
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            MouseArea {
                                id: resItemMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const name = modelData.name || ""
                                    const admin1 = modelData.admin1 || ""
                                    const lat = modelData.lat
                                    const lon = modelData.lon
                                    searchWrap.commitSelection(name, admin1, lat, lon)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- 状态 1：未选择城市 ----
    Rectangle {
        visible: !weatherService.hasCity
        anchors.fill: parent
        radius: 18
        bottomLeftRadius: 26
        bottomRightRadius: 26
        color: Qt.rgba(1, 1, 1, 0.065)

        Column {
            anchors.centerIn: parent
            spacing: 12
            width: Math.min(360, parent.width - 32)

            WeatherSearchBar {
                width: parent.width
                showRefresh: false
            }

            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 64
                height: 64
                source: "image://wxicon/glyph/sunCloud"
                sourceSize.width: 128
                sourceSize.height: 128
                opacity: 0.9
                smooth: true
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "选一个城市看天气"
                color: Qt.rgba(1, 1, 1, 0.92)
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "在上面搜索城市，或者点「定位」按网络位置自动找"
                color: Qt.rgba(1, 1, 1, 0.58)
                font.pixelSize: 12
            }
        }
    }

    // ---- 状态 2：已选城市但正在获取 / 获取失败 ----
    Rectangle {
        visible: weatherService.hasCity && !weatherService.hasData
        anchors.fill: parent
        radius: 18
        bottomLeftRadius: 26
        bottomRightRadius: 26
        color: Qt.rgba(1, 1, 1, 0.065)

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 14

            WeatherSearchBar {
                Layout.fillWidth: true
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    text: weatherService.errorText.length > 0 ? weatherService.errorText : "正在获取天气…"
                    color: Qt.rgba(1, 1, 1, 0.45)
                    font.pixelSize: 13
                }
            }
        }
    }

    // ---- 状态 3：完整双栏天气面板（1:1 复刻原版 .wx-wrap） ----
    RowLayout {
        visible: weatherService.hasCity && weatherService.hasData
        anchors.fill: parent
        spacing: 10

        // 左栏：实况渐变卡片 (.wx-now, 300px)
        Rectangle {
            Layout.preferredWidth: 300
            Layout.fillHeight: true
            radius: 18
            bottomLeftRadius: 26
            clip: true

            gradient: Gradient {
                GradientStop { position: 0.0; color: weatherService.gradTop }
                GradientStop { position: 1.0; color: weatherService.gradBottom }
            }

            // 右上角 76x76 天气大图标 (.wx-glyph)
            Image {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.top: parent.top
                anchors.topMargin: 34
                width: 76
                height: 76
                source: "image://wxicon/glyph/" + weatherService.currentKind
                sourceSize.width: 152
                sourceSize.height: 152
                smooth: true
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: 14
                anchors.bottomMargin: 14
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 0

                // 城市名 + 省/州名 (.wx-city)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5

                    Text {
                        text: weatherService.cityName
                        color: "#FFFFFF"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignBaseline
                    }
                    Text {
                        visible: weatherService.cityAdmin1.length > 0 && weatherService.cityAdmin1 !== weatherService.cityName
                        text: weatherService.cityAdmin1
                        color: Qt.rgba(1, 1, 1, 0.70)
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        Layout.alignment: Qt.AlignBaseline
                    }
                    Item { Layout.fillWidth: true }
                }

                // 64px 大字号温度 (.wx-temp)
                Text {
                    Layout.topMargin: 4
                    text: weatherService.currentTemp + "°"
                    color: "#FFFFFF"
                    font.pixelSize: 64
                    font.weight: Font.ExtraLight
                    font.letterSpacing: -2
                    lineHeight: 0.96
                }

                // 天气状况 (.wx-cond)
                Text {
                    Layout.topMargin: 2
                    text: weatherService.currentCondition
                    color: "#FFFFFF"
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                // 最高/最低温 (.wx-hl)
                Text {
                    Layout.topMargin: 2
                    text: "最高 " + weatherService.todayMax + "°  最低 " + weatherService.todayMin + "°"
                    color: Qt.rgba(1, 1, 1, 0.85)
                    font.pixelSize: 13
                }

                Item { Layout.fillHeight: true }

                // 底部 2x3 实况卡片 (.wx-facts)
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    rowSpacing: 6
                    columnSpacing: 6

                    Repeater {
                        model: [
                            { icon: "thermo",   label: "体感",   val: weatherService.currentFeels + "°",    unit: "" },
                            { icon: "humidity", label: "湿度",   val: weatherService.currentHumidity + "%", unit: "" },
                            { icon: "sunrise",  label: "日出",   val: weatherService.todaySunrise,          unit: "" },
                            { icon: "sunset",   label: "日落",   val: weatherService.todaySunset,           unit: "" },
                            { icon: "wind",     label: "风速",   val: String(weatherService.currentWind),   unit: " km/h" },
                            { icon: "uv",       label: "紫外线", val: weatherService.todayUvText,           unit: "" }
                        ]
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 46
                            radius: 10
                            color: Qt.rgba(0, 0, 0, 0.16)

                            Column {
                                anchors.fill: parent
                                anchors.topMargin: 6
                                anchors.bottomMargin: 6
                                anchors.leftMargin: 9
                                anchors.rightMargin: 9
                                spacing: 2

                                Row {
                                    spacing: 4
                                    Image {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 11
                                        height: 11
                                        source: "image://wxicon/ui/" + modelData.icon + "/ffffff"
                                        sourceSize.width: 22
                                        sourceSize.height: 22
                                        opacity: 0.72
                                        smooth: true
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.label
                                        color: Qt.rgba(1, 1, 1, 0.70)
                                        font.pixelSize: 11
                                    }
                                }

                                RowLayout {
                                    spacing: 0
                                    Text {
                                        text: modelData.val
                                        color: "#FFFFFF"
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        Layout.alignment: Qt.AlignBaseline
                                    }
                                    Text {
                                        visible: modelData.unit.length > 0
                                        text: modelData.unit
                                        color: Qt.rgba(1, 1, 1, 0.88)
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                        Layout.alignment: Qt.AlignBaseline
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // 右栏：搜索栏 + 24 小时逐时预报 + 7 日预报 (.hub-card.wx-right)
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 18
            bottomRightRadius: 26
            color: Qt.rgba(1, 1, 1, 0.065)

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: 12
                anchors.bottomMargin: 10
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 8

                WeatherSearchBar {
                    Layout.fillWidth: true
                }

                // 24 小时横向预报条 (.wx-hours)
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 80
                    clip: true

                    ListView {
                        id: hourlyList
                        anchors.fill: parent
                        orientation: ListView.Horizontal
                        spacing: 2
                        boundsBehavior: Flickable.StopAtBounds
                        model: weatherService.hourlyModel

                        delegate: Item {
                            width: 44
                            height: hourlyList.height

                            Column {
                                anchors.centerIn: parent
                                spacing: 4

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.label || ""
                                    color: Qt.rgba(1, 1, 1, 0.58)
                                    font.pixelSize: 11
                                }

                                Image {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 24
                                    height: 24
                                    source: "image://wxicon/glyph/" + (modelData.kind || "cloud")
                                    sourceSize.width: 48
                                    sourceSize.height: 48
                                    smooth: true
                                }

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    height: 11
                                    text: modelData.popText || ""
                                    color: "#64D2FF"
                                    font.pixelSize: 10
                                    font.weight: Font.Medium
                                }

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.temp + "°"
                                    color: "#FFFFFF"
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                            }
                        }
                    }

                    // 滚轮横向滚动 24 小时列表
                    WheelHandler {
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: function(event) {
                            var delta = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                            var maxX = Math.max(0, hourlyList.contentWidth - hourlyList.width)
                            hourlyList.contentX = Math.max(0, Math.min(maxX, hourlyList.contentX - delta * 0.6))
                        }
                    }
                }

                // 未来 7 天温度区间列表 (.wx-days)
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: weatherService.dailyModel

                    delegate: Item {
                        width: ListView.view.width
                        height: 30

                        Rectangle {
                            visible: index > 0
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: 1
                            color: Qt.rgba(1, 1, 1, 0.08)
                        }

                        RowLayout {
                            anchors.fill: parent
                            spacing: 8

                            Text {
                                Layout.preferredWidth: 44
                                text: modelData.dayLabel || ""
                                color: Qt.rgba(1, 1, 1, 0.92)
                                font.pixelSize: 13
                                font.weight: index === 0 ? Font.DemiBold : Font.Normal
                            }

                            Item {
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 22
                                Image {
                                    anchors.centerIn: parent
                                    width: 22
                                    height: 22
                                    source: "image://wxicon/glyph/" + (modelData.kind || "cloud")
                                    sourceSize.width: 44
                                    sourceSize.height: 44
                                    smooth: true
                                }
                            }

                            Text {
                                Layout.preferredWidth: 34
                                horizontalAlignment: Text.AlignRight
                                text: modelData.minTemp + "°"
                                color: Qt.rgba(1, 1, 1, 0.58)
                                font.pixelSize: 13
                            }

                            // 温度渐变条 (.wx-bar)
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 4
                                radius: 2
                                color: Qt.rgba(1, 1, 1, 0.10)

                                Rectangle {
                                    x: parent.width * (modelData.barLeft || 0)
                                    width: Math.max(6, parent.width * (modelData.barWidth || 0.1))
                                    height: parent.height
                                    radius: 2
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.0; color: modelData.colorStart || "#64d2ff" }
                                        GradientStop { position: 0.5; color: modelData.colorMid || "#ffd60a" }
                                        GradientStop { position: 1.0; color: modelData.colorEnd || "#ff9f0a" }
                                    }
                                }
                            }

                            Text {
                                Layout.preferredWidth: 34
                                text: modelData.maxTemp + "°"
                                color: "#FFFFFF"
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                        }
                    }
                }

                // 底部更新时间与数据来源
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    text: weatherService.updatedText
                    color: Qt.rgba(1, 1, 1, 0.36)
                    font.pixelSize: 11
                }
            }
        }
    }

    // 底部轻量提示条（例如定位失败）
    Rectangle {
        visible: weatherService.toastText.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        z: 40
        height: 28
        width: toastLbl.implicitWidth + 24
        radius: 14
        color: Qt.rgba(0.15, 0.15, 0.16, 0.94)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.14)

        Text {
            id: toastLbl
            anchors.centerIn: parent
            text: weatherService.toastText
            color: "#FFFFFF"
            font.pixelSize: 12
        }
    }
}
