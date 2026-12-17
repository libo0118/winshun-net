import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: connRoot

    property bool searchOpen: controller.connectionFilter.length > 0
    property string selectedConnId: ""
    property var selectedConn: null

    readonly property bool hasProcessNames: {
        const _cnt = controller.proxyConnectionsCount
        const _tier = controller.proxyTier
        const _src = controller.effectiveProxySource
        const m = controller.connectionModel
        if (!m || m.count <= 0) return false
        const sample = Math.min(m.count, 16)
        for (let i = 0; i < sample; ++i) {
            const p = String(m.data(m.index(i, 0), 262) || "").trim()
            if (p.length > 0 && p !== "-") return true
        }
        return false
    }

    function focusSearch() {
        searchOpen = true
        searchField.forceActiveFocus()
        searchField.selectAll()
    }

    function handleEscape() {
        if (connMoreMenu.visible) {
            connMoreMenu.close()
            return true
        }
        if (searchOpen) {
            searchField.text = ""
            controller.connectionFilter = ""
            searchOpen = false
            return true
        }
        return false
    }

    function isMeshOrDirectChain(chains, host) {
        const ch = String(chains || "").toLowerCase()
        if (ch.indexOf("direct") >= 0 || ch.indexOf("easytier") >= 0 || ch.indexOf("直连") >= 0) {
            return true
        }
        const h = String(host || "")
        if (h.startsWith("10.126.") || h.startsWith("10.66.") || h.startsWith("10.144.") || h.startsWith("10.88.")) {
            return true
        }
        return false
    }

    function selectConnectionRow(item) {
        selectedConnId = String(item.id || "")
        selectedConn = {
            id: String(item.id || ""),
            processName: String(item.processName || "-"),
            host: String(item.host || "-"),
            network: String(item.network || ""),
            rule: String(item.rule || "-"),
            chains: String(item.chains || "-"),
            downloadText: String(item.downloadText || "0 B"),
            uploadText: String(item.uploadText || "0 B"),
            startTime: String(item.startTime || "-")
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // 58px Autonomous View Header
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 58

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                spacing: 10

                Text {
                    text: "连接"
                    color: theme.text
                    font.pixelSize: theme.fontSizeTitle
                    font.weight: Font.Bold
                }

                Text {
                    visible: controller.proxyConnectionsCount > 0
                    text: String(controller.proxyConnectionsCount)
                    color: theme.faint
                    font.pixelSize: theme.fontSizeSmall
                }

                Item { Layout.fillWidth: true }

                UiControls.NetTextField {
                    id: searchField
                    visible: connRoot.searchOpen
                    Layout.preferredWidth: 240
                    placeholderText: "筛选进程、主机或链路..."
                    text: controller.connectionFilter
                    onTextChanged: {
                        if (controller.connectionFilter !== text) {
                            controller.connectionFilter = text
                        }
                    }
                    Keys.onEscapePressed: {
                        searchField.text = ""
                        controller.connectionFilter = ""
                        connRoot.searchOpen = false
                    }
                }

                UiControls.NetIconPillGroup {
                    UiControls.NetIconButton {
                        visible: connRoot.searchOpen
                        iconName: "close"
                        iconSize: 15
                        buttonSize: 28
                        iconColor: theme.text
                        tooltipText: "收起筛选"
                        onClicked: {
                            searchField.text = ""
                            controller.connectionFilter = ""
                            connRoot.searchOpen = false
                        }
                    }

                    UiControls.NetIconButton {
                        visible: !connRoot.searchOpen
                        iconName: "search"
                        iconSize: 16
                        buttonSize: 28
                        iconColor: theme.text
                        tooltipText: "搜索连接 (Ctrl+F)"
                        onClicked: connRoot.focusSearch()
                    }

                    UiControls.NetIconButton {
                        id: connMoreBtn
                        iconName: "more"
                        iconSize: 16
                        buttonSize: 28
                        iconColor: theme.text
                        tooltipText: "更多操作"
                        onClicked: {
                            const pt = connMoreBtn.mapToItem(connRoot, 0, connMoreBtn.height)
                            connMoreMenu.x = Math.max(12, Math.min(connRoot.width - connMoreMenu.width - 12, Math.floor(pt.x + connMoreBtn.width - connMoreMenu.width)))
                            connMoreMenu.y = Math.floor(pt.y + 6)
                            connMoreMenu.open()
                        }
                    }
                }
            }
        }

        // =====================================================================
        // Split-Pane Workspace: Left 62% List + Right 38% Detail
        // =====================================================================
        Item {
            id: splitArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 22
            Layout.rightMargin: 22
            Layout.bottomMargin: 18

            readonly property int paneGap: 12
            readonly property int leftWidth: Math.max(320, Math.floor((width - paneGap) * 0.62))
            readonly property int rightWidth: Math.max(220, width - paneGap - leftWidth)

            // Left Pane: Zebra-Striped Virtualized Connections List
            UiControls.NetCard {
                id: leftPane
                x: 0
                y: 0
                width: splitArea.leftWidth
                height: splitArea.height
                elevated: true
                customRadius: 20

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 6

                    // Compact Column Header
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        Layout.preferredHeight: 26
                        spacing: 8

                        Text {
                            visible: connRoot.hasProcessNames
                            Layout.preferredWidth: 106
                            text: "进程"
                            color: theme.faint
                            font.pixelSize: theme.fontSizeCaption
                            font.weight: Font.Bold
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "目标"
                            color: theme.faint
                            font.pixelSize: theme.fontSizeCaption
                            font.weight: Font.Bold
                        }

                        Text {
                            Layout.preferredWidth: connRoot.hasProcessNames ? 106 : 132
                            text: "链路"
                            color: theme.faint
                            font.pixelSize: theme.fontSizeCaption
                            font.weight: Font.Bold
                        }

                        Text {
                            Layout.preferredWidth: 78
                            horizontalAlignment: Text.AlignRight
                            text: "流量"
                            color: theme.faint
                            font.pixelSize: theme.fontSizeCaption
                            font.weight: Font.Bold
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.hairline
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        ColumnLayout {
                            visible: controller.connectionModel.count === 0
                            anchors.centerIn: parent
                            spacing: 8

                            NetIcon {
                                Layout.alignment: Qt.AlignHCenter
                                name: "connections"
                                size: 28
                                color: theme.faint
                            }

                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: controller.connectionFilter.length > 0
                                    ? "无匹配连接"
                                    : ((controller.proxyRunning || controller.proxyTier === "L1") ? "暂无活跃连接" : "代理内核待机中")
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                            }
                        }

                        ListView {
                            id: connListView
                            visible: controller.connectionModel.count > 0
                            anchors.fill: parent
                            clip: true
                            reuseItems: true
                            model: controller.connectionModel
                            spacing: 2

                            ScrollBar.vertical: ScrollBar {
                                policy: ScrollBar.AsNeeded
                                width: 6
                            }

                            delegate: Rectangle {
                                id: connRow
                                required property int index
                                required property string id
                                required property string processName
                                required property string host
                                required property string network
                                required property string rule
                                required property string chains
                                required property string downloadText
                                required property string uploadText
                                required property string startTime

                                readonly property bool isSelected: connRoot.selectedConnId.length > 0 && connRoot.selectedConnId === id
                                readonly property bool isMeshChain: connRoot.isMeshOrDirectChain(chains, host)

                                width: ListView.view ? Math.max(0, ListView.view.width - 8) : 0
                                height: 38
                                radius: theme.rounded ? 10 : 0
                                color: isSelected
                                    ? theme.accentSoft
                                    : (rowMouse.containsMouse
                                        ? theme.hover
                                        : (index % 2 === 0 ? theme.cardSurface : "transparent"))

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 8

                                    Text {
                                        visible: connRoot.hasProcessNames
                                        Layout.preferredWidth: 106
                                        text: connRow.processName || "-"
                                        color: connRow.isSelected ? theme.accent : theme.text
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: connRow.isSelected ? Font.Bold : Font.Normal
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: connRow.host || "-"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeCaption
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.preferredWidth: connRoot.hasProcessNames ? 106 : 132
                                        text: connRow.chains || "-"
                                        color: connRow.isMeshChain ? theme.meshAccent : theme.subtext
                                        font.pixelSize: theme.fontSizeCaption
                                        font.weight: connRow.isMeshChain ? Font.Bold : Font.Normal
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.preferredWidth: 78
                                        horizontalAlignment: Text.AlignRight
                                        text: connRow.downloadText || "0 B"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeCaption
                                        elide: Text.ElideRight
                                    }
                                }

                                MouseArea {
                                    id: rowMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: connRoot.selectConnectionRow({
                                        id: connRow.id,
                                        processName: connRow.processName,
                                        host: connRow.host,
                                        network: connRow.network,
                                        rule: connRow.rule,
                                        chains: connRow.chains,
                                        downloadText: connRow.downloadText,
                                        uploadText: connRow.uploadText,
                                        startTime: connRow.startTime
                                    })
                                }
                            }
                        }
                    }
                }
            }

            // Right Pane: Lightweight Selected Connection Detail Card
            UiControls.NetCard {
                id: rightPane
                x: splitArea.leftWidth + splitArea.paneGap
                y: 0
                width: splitArea.rightWidth
                height: splitArea.height
                elevated: true
                customRadius: 20

                readonly property bool selectedIsMesh: connRoot.selectedConn !== null
                    && connRoot.isMeshOrDirectChain(connRoot.selectedConn.chains, connRoot.selectedConn.host)

                // Empty placeholder
                ColumnLayout {
                    visible: connRoot.selectedConn === null
                    anchors.centerIn: parent
                    width: Math.max(180, parent.width - 40)
                    spacing: 8

                    NetIcon {
                        Layout.alignment: Qt.AlignHCenter
                        name: "info"
                        size: 28
                        color: theme.faint
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "选择连接查看详情"
                        color: theme.subtext
                        font.pixelSize: theme.fontSizeSmall
                        font.weight: Font.Bold
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: "点击左侧任意连接查看链路与流量明细"
                        color: theme.faint
                        font.pixelSize: theme.fontSizeCaption
                    }
                }

                // Detail view
                ColumnLayout {
                    visible: connRoot.selectedConn !== null
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            text: connRoot.selectedConn
                                ? ((connRoot.selectedConn.processName && connRoot.selectedConn.processName !== "-")
                                    ? connRoot.selectedConn.processName
                                    : "连接详情")
                                : ""
                            color: theme.text
                            font.pixelSize: theme.fontSizeSection
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        UiControls.NetBadge {
                            visible: rightPane.selectedIsMesh
                            tone: "mesh"
                            text: "直连/组网"
                        }

                        UiControls.NetBadge {
                            visible: connRoot.selectedConn !== null && connRoot.selectedConn.network.length > 0
                            tone: "accent"
                            text: connRoot.selectedConn ? connRoot.selectedConn.network.toUpperCase() : ""
                        }

                        UiControls.NetIconButton {
                            iconName: "copy"
                            tooltipText: "复制目标地址"
                            onClicked: {
                                if (connRoot.selectedConn && connRoot.selectedConn.host.length > 0) {
                                    controller.copyText(connRoot.selectedConn.host)
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.hairline
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        // Target Host
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Text {
                                text: "目标主机"
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                            }
                            Text {
                                Layout.fillWidth: true
                                text: connRoot.selectedConn ? connRoot.selectedConn.host : "-"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                wrapMode: Text.WrapAnywhere
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                        // Rule
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { text: "命中规则"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                            Item { Layout.fillWidth: true }
                            Text {
                                Layout.maximumWidth: Math.max(100, rightPane.width - 110)
                                text: connRoot.selectedConn ? connRoot.selectedConn.rule : "-"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                elide: Text.ElideRight
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                        // Chains
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { text: "代理链路"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                            Item { Layout.fillWidth: true }
                            Text {
                                Layout.maximumWidth: Math.max(100, rightPane.width - 110)
                                text: connRoot.selectedConn ? connRoot.selectedConn.chains : "-"
                                color: rightPane.selectedIsMesh ? theme.meshAccent : theme.accent
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                        // Traffic
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { text: "下载 / 上传"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: connRoot.selectedConn
                                    ? (connRoot.selectedConn.downloadText + " / " + connRoot.selectedConn.uploadText)
                                    : "-"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                        // Start Time
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { text: "开始时间"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                            Item { Layout.fillWidth: true }
                            Text {
                                Layout.maximumWidth: Math.max(100, rightPane.width - 110)
                                text: connRoot.selectedConn ? connRoot.selectedConn.startTime : "-"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeCaption
                                elide: Text.ElideRight
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    UiControls.NetButton {
                        Layout.fillWidth: true
                        dangerStyle: true
                        text: "断开此连接"
                        enabled: !controller.busy && connRoot.selectedConn !== null && connRoot.selectedConn.id.length > 0
                        onClicked: {
                            if (connRoot.selectedConn) {
                                const cid = connRoot.selectedConn.id
                                connRoot.selectedConnId = ""
                                connRoot.selectedConn = null
                                controller.closeConnection(cid)
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Header Overflow Menu
    // =========================================================================
    Popup {
        id: connMoreMenu
        width: 184
        padding: 6
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: UiControls.NetCard {
            elevated: true
            customRadius: 16
            color: theme.surface
        }

        contentItem: ColumnLayout {
            spacing: 2

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 36
                radius: theme.rounded ? 10 : 0
                color: flushMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10
                    NetIcon { name: "refresh"; size: 15; color: theme.subtext }
                    Text { Layout.fillWidth: true; text: "刷新 DNS 缓存"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                }

                MouseArea {
                    id: flushMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    enabled: !controller.busy
                    onClicked: {
                        connMoreMenu.close()
                        controller.flushDnsCache()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.topMargin: 2
                Layout.bottomMargin: 2
                Layout.preferredHeight: 1
                color: theme.hairline
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 36
                radius: theme.rounded ? 10 : 0
                color: closeAllMouse.containsMouse && controller.proxyConnectionsCount > 0
                    ? theme.withAlpha(theme.delayBad, theme.dark ? 0.18 : 0.10)
                    : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10
                    NetIcon {
                        name: "close"
                        size: 15
                        color: controller.proxyConnectionsCount > 0 ? theme.delayBad : theme.faint
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "断开全部连接"
                        color: controller.proxyConnectionsCount > 0 ? theme.delayBad : theme.faint
                        font.pixelSize: theme.fontSizeSmall
                    }
                }

                MouseArea {
                    id: closeAllMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: controller.proxyConnectionsCount > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
                    enabled: !controller.busy && controller.proxyConnectionsCount > 0
                    onClicked: {
                        connMoreMenu.close()
                        connRoot.selectedConnId = ""
                        connRoot.selectedConn = null
                        controller.closeAllConnections()
                    }
                }
            }
        }
    }
}
