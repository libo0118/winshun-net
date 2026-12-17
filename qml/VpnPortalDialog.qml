import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: portalPopup

    property string targetInstanceId: ""
    property bool loading: false
    property var summary: ({})
    property int selectedClientIndex: -1

    readonly property bool hasData: Boolean(summary && summary.available)
    readonly property string errorText: (summary && summary.errorMsg) ? String(summary.errorMsg) : ""
    readonly property string vpnTypeText: (summary && summary.vpnType) ? String(summary.vpnType) : "WireGuard"
    readonly property string listenerText: (summary && summary.listener) ? String(summary.listener) : ""
    readonly property string rootConfigText: (summary && summary.clientConfig) ? String(summary.clientConfig) : ""
    readonly property var clientList: (summary && Array.isArray(summary.clients)) ? summary.clients : []
    readonly property var connectedClients: (summary && Array.isArray(summary.connectedClients)) ? summary.connectedClients : []

    readonly property var activeClient: (selectedClientIndex >= 0 && selectedClientIndex < clientList.length)
        ? clientList[selectedClientIndex]
        : null

    readonly property string displayedConfig: {
        if (activeClient && activeClient.clientConfig && String(activeClient.clientConfig).trim().length > 0) {
            return String(activeClient.clientConfig)
        }
        return rootConfigText
    }

    modal: true
    focus: true
    padding: 0
    anchors.centerIn: Overlay.overlay
    width: Math.max(420, Math.min(820, (Overlay.overlay ? Overlay.overlay.width : 980) - 64))
    height: Math.max(360, Math.min(620, (Overlay.overlay ? Overlay.overlay.height : 680) - 56))
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onOpened: {
        controller.setDialogOpen(true)
        if (!hasData && !loading) {
            refreshPortal()
        }
    }
    onClosed: {
        controller.setDialogOpen(false)
    }
    Component.onDestruction: {
        controller.setDialogOpen(false)
    }

    function openForInstance(instId) {
        targetInstanceId = instId ? String(instId) : String(controller.selectedInstanceId || "")
        selectedClientIndex = -1
        summary = ({})
        open()
    }

    function refreshPortal() {
        const id = targetInstanceId.length > 0 ? targetInstanceId : String(controller.selectedInstanceId || "")
        if (id.length === 0) {
            loading = false
            summary = {
                available: false,
                errorMsg: "当前未选择任何组网实例"
            }
            return
        }
        targetInstanceId = id
        loading = true
        controller.fetchVpnPortalInfo(id)
    }

    Connections {
        target: controller
        function onVpnPortalReady(res) {
            if (!portalPopup.visible) return
            portalPopup.loading = false
            portalPopup.summary = res || ({})
            if (portalPopup.clientList.length > 0 && portalPopup.selectedClientIndex >= portalPopup.clientList.length) {
                portalPopup.selectedClientIndex = -1
            }
        }
    }

    function stateColor(stateRaw) {
        const s = String(stateRaw || "").toLowerCase()
        if (s.indexOf("connected") >= 0 || s.indexOf("active") >= 0 || s.indexOf("running") >= 0) {
            return theme.delayGood
        }
        if (s.indexOf("error") >= 0 || s.indexOf("fail") >= 0) {
            return theme.delayBad
        }
        if (s.indexOf("idle") >= 0 || s.indexOf("wait") >= 0) {
            return theme.delayWarn
        }
        return theme.subtext
    }

    Overlay.modal: Rectangle {
        color: theme.withAlpha("#000000", theme.dark ? 0.54 : 0.28)
    }

    background: UiControls.NetCard {
        elevated: true
        customRadius: 20
        color: theme.surface
    }

    contentItem: ColumnLayout {
        spacing: 0

        // =====================================================================
        // Dialog Header
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 58

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    radius: theme.rounded ? 16 : 0
                    color: theme.meshAccentSoft

                    NetIcon {
                        anchors.centerIn: parent
                        name: "vpn"
                        size: 16
                        color: theme.meshAccent
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Text {
                        text: "WireGuard VPN Portal"
                        color: theme.text
                        font.pixelSize: theme.fontSizeSection
                        font.weight: Font.Bold
                    }

                    Text {
                        visible: portalPopup.listenerText.length > 0 || portalPopup.vpnTypeText.length > 0
                        text: portalPopup.vpnTypeText + (portalPopup.listenerText.length > 0 ? (" · " + portalPopup.listenerText) : "")
                        color: theme.subtext
                        font.pixelSize: theme.fontSizeCaption
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }

                UiControls.NetButton {
                    compact: true
                    tonalStyle: true
                    iconName: "refresh"
                    text: portalPopup.loading ? "查询中…" : "刷新"
                    enabled: !portalPopup.loading && !controller.busy
                    onClicked: portalPopup.refreshPortal()
                }

                UiControls.NetCloseButton {
                    onClicked: portalPopup.close()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: theme.hairline
            }
        }

        // =====================================================================
        // Dialog Body
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Unavailable / Error State
            ColumnLayout {
                visible: !portalPopup.hasData
                anchors.centerIn: parent
                width: Math.max(200, Math.min(440, parent.width - 48))
                spacing: 10

                NetIcon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "vpn"
                    size: 32
                    color: theme.faint
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: portalPopup.errorText.length > 0 ? portalPopup.errorText : "当前实例未启用 VPN Portal 或尚未运行"
                    color: theme.text
                    font.pixelSize: theme.fontSizeBody
                    font.weight: Font.Bold
                    wrapMode: Text.WordWrap
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "请先在「组网 → 配置 → 高级组网参数」中启用 WireGuard VPN Portal 并启动该实例。"
                    color: theme.subtext
                    font.pixelSize: theme.fontSizeSmall
                    wrapMode: Text.WordWrap
                }

                UiControls.NetButton {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 6
                    tonalStyle: true
                    pill: true
                    iconName: "config"
                    text: "前往组网配置"
                    onClicked: {
                        portalPopup.close()
                        controller.openPage(2)
                        controller.meshSubtab = 1
                    }
                }
            }

            // Available Content
            ColumnLayout {
                visible: portalPopup.hasData
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                // Top Summary Strip
                UiControls.NetCard {
                    Layout.fillWidth: true
                    blockTone: true
                    customRadius: 14
                    implicitHeight: portalSummaryRow.implicitHeight + 18

                    RowLayout {
                        id: portalSummaryRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 10

                        UiControls.NetBadge {
                            text: portalPopup.vpnTypeText
                            bgColor: theme.meshAccentSoft
                            textColor: theme.meshAccent
                            boldText: true
                        }

                        Text {
                            Layout.fillWidth: true
                            text: portalPopup.listenerText.length > 0 ? ("监听：" + portalPopup.listenerText) : "已就绪"
                            color: theme.text
                            font.pixelSize: theme.fontSizeSmall
                            elide: Text.ElideRight
                        }

                        UiControls.NetBadge {
                            text: "客户端 " + Math.max(portalPopup.clientList.length, portalPopup.connectedClients.length)
                            bgColor: theme.cardSurface
                            textColor: theme.subtext
                        }

                        UiControls.NetButton {
                            visible: portalPopup.listenerText.length > 0
                            compact: true
                            subtleStyle: true
                            iconName: "copy"
                            text: "复制监听"
                            onClicked: controller.copyText(portalPopup.listenerText)
                        }
                    }
                }

                // Main Split: Clients List (Left) + WireGuard Config Preview (Right)
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    // Left: Clients List (shown when structured clients exist)
                    UiControls.NetCard {
                        visible: portalPopup.clientList.length > 0
                        Layout.preferredWidth: 250
                        Layout.fillHeight: true
                        blockTone: true
                        customRadius: 16

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    Layout.fillWidth: true
                                    text: "客户端列表"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    font.weight: Font.Bold
                                }

                                UiControls.NetButton {
                                    visible: portalPopup.selectedClientIndex >= 0
                                    compact: true
                                    subtleStyle: true
                                    text: "默认配置"
                                    onClicked: portalPopup.selectedClientIndex = -1
                                }
                            }

                            ListView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                reuseItems: true
                                spacing: 6
                                model: portalPopup.clientList
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                                delegate: Rectangle {
                                    id: clientRow
                                    required property var modelData
                                    required property int index

                                    readonly property bool selected: portalPopup.selectedClientIndex === index

                                    width: ListView.view ? Math.max(0, ListView.view.width - 4) : 220
                                    implicitHeight: clientCol.implicitHeight + 16
                                    radius: theme.rounded ? 12 : 0
                                    color: selected
                                        ? theme.meshAccentSoft
                                        : (clientMouse.containsMouse ? theme.hover : theme.surface)
                                    border.width: selected ? 1.5 : 0
                                    border.color: selected ? theme.meshAccent : "transparent"

                                    ColumnLayout {
                                        id: clientCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 8
                                        spacing: 3

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                Layout.fillWidth: true
                                                text: String(clientRow.modelData.name || ("客户端 #" + (clientRow.index + 1)))
                                                color: theme.text
                                                font.pixelSize: theme.fontSizeSmall
                                                font.weight: Font.Bold
                                                elide: Text.ElideRight
                                            }

                                            Text {
                                                visible: Boolean(clientRow.modelData.state)
                                                text: String(clientRow.modelData.state || "")
                                                color: portalPopup.stateColor(clientRow.modelData.stateRaw || clientRow.modelData.state)
                                                font.pixelSize: theme.fontSizeCaption
                                                font.weight: Font.Bold
                                            }
                                        }

                                        Text {
                                            visible: Boolean(clientRow.modelData.virtualIp || clientRow.modelData.tunnelIp)
                                            Layout.fillWidth: true
                                            text: String(clientRow.modelData.virtualIp || clientRow.modelData.tunnelIp || "")
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            visible: Boolean(clientRow.modelData.endpoint)
                                            Layout.fillWidth: true
                                            text: String(clientRow.modelData.endpoint || "")
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                            elide: Text.ElideMiddle
                                        }
                                    }

                                    MouseArea {
                                        id: clientMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: portalPopup.selectedClientIndex = clientRow.index
                                    }
                                }
                            }
                        }
                    }

                    // Right: WireGuard Configuration Viewer
                    UiControls.NetCard {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        blockTone: true
                        customRadius: 16

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: portalPopup.activeClient
                                        ? ("客户端配置 · " + String(portalPopup.activeClient.name || ""))
                                        : "WireGuard 客户端配置"
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeSmall
                                    font.weight: Font.Bold
                                    elide: Text.ElideRight
                                }

                                UiControls.NetButton {
                                    compact: true
                                    meshStyle: true
                                    iconName: "copy"
                                    text: "复制配置"
                                    enabled: portalPopup.displayedConfig.trim().length > 0
                                    onClicked: controller.copyText(portalPopup.displayedConfig)
                                }
                            }

                            // Connected Clients Chips (if simple string list without structured clients)
                            Flow {
                                visible: portalPopup.clientList.length === 0 && portalPopup.connectedClients.length > 0
                                Layout.fillWidth: true
                                spacing: 6

                                Repeater {
                                    model: portalPopup.connectedClients
                                    delegate: UiControls.NetBadge {
                                        required property var modelData
                                        text: String(modelData)
                                        bgColor: theme.successBg
                                        textColor: theme.successText
                                        dotColor: theme.delayGood
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: theme.rounded ? 12 : 0
                                color: theme.surface
                                border.width: 1
                                border.color: theme.hairline

                                ScrollView {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    clip: true
                                    contentWidth: availableWidth
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                                    TextArea {
                                        readOnly: true
                                        selectByMouse: true
                                        wrapMode: TextEdit.WrapAnywhere
                                        text: portalPopup.displayedConfig.length > 0
                                            ? portalPopup.displayedConfig
                                            : "# 当前未返回可复制的 WireGuard 客户端配置"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSmall
                                        font.family: "Consolas"
                                        padding: 10
                                        background: Item {}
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
