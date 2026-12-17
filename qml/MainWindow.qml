import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: mainWindow
    visible: false
    width: 1080
    height: 720
    minimumWidth: 880
    minimumHeight: 580
    color: theme.page
    title: "Win顺 智能网络"

    palette.window: theme.surface
    palette.windowText: theme.text
    palette.base: theme.surface
    palette.text: theme.text
    palette.button: theme.cardSurface
    palette.buttonText: theme.text
    palette.highlight: theme.accentFill
    palette.highlightedText: theme.accentText

    property bool sidebarCollapsed: false
    property bool toastVisible: false
    property string toastText: ""
    property bool toastIsError: false
    property bool legacyBannerDismissed: false

    property string pendingDeleteId: ""
    property string pendingDeleteName: ""
    property string pendingVpnInstanceId: ""
    property var pendingVpnSummary: null

    // Sticky lazy-loaded tab slots (zero switch flash, zero startup cost for unvisited tabs)
    property int lastActiveTab: controller.activeTab
    property bool tabLoaded0: controller.activeTab === 0
    property bool tabLoaded1: controller.activeTab === 1
    property bool tabLoaded2: controller.activeTab === 2
    property bool tabLoaded3: controller.activeTab === 3
    property bool tabLoaded4: controller.activeTab === 4
    property bool tabLoaded5: controller.activeTab === 5

    readonly property var legacyInfo: controller.legacyDetection || ({})
    readonly property bool legacyConflictActive: !legacyBannerDismissed
        && (Boolean(legacyInfo.legacyMihomoProcessRunning) || Boolean(legacyInfo.legacyEasyTierProcessRunning))
    readonly property string legacyConflictText: {
        const mh = Boolean(legacyInfo.legacyMihomoProcessRunning)
        const et = Boolean(legacyInfo.legacyEasyTierProcessRunning)
        if (mh && et) return "检测到旧版 Mihomo 与 EasyTier 独立插件正在运行，建议停用旧插件并导入配置"
        if (mh) return "检测到旧版 Mihomo 独立插件正在运行，可能与当前代理端口冲突"
        if (et) return "检测到旧版 EasyTier 独立插件正在运行，可能与当前组网网卡冲突"
        return ""
    }

    readonly property var navItems: [
        { title: "仪表盘", icon: "dashboard", fillIcon: "dashboard_fill", isMesh: false },
        { title: "代理", icon: "proxies", fillIcon: "proxies_fill", isMesh: false },
        { title: "组网", icon: "peers", fillIcon: "peers_fill", isMesh: true },
        { title: "配置", icon: "profiles", fillIcon: "profiles_fill", isMesh: false },
        { title: "连接", icon: "connections", fillIcon: "connections_fill", isMesh: false },
        { title: "工具", icon: "tools", fillIcon: "tools_fill", isMesh: false }
    ]

    function markTabLoaded(tabIdx) {
        if (tabIdx === 0) tabLoaded0 = true
        else if (tabIdx === 1) tabLoaded1 = true
        else if (tabIdx === 2) tabLoaded2 = true
        else if (tabIdx === 3) tabLoaded3 = true
        else if (tabIdx === 4) tabLoaded4 = true
        else if (tabIdx === 5) tabLoaded5 = true
    }

    function pageItemForTab(tabIdx) {
        switch (tabIdx) {
        case 0: return tabLoader0.item
        case 1: return tabLoader1.item
        case 2: return tabLoader2.item
        case 3: return tabLoader3.item
        case 4: return tabLoader4.item
        case 5: return tabLoader5.item
        default: return tabLoader0.item
        }
    }

    function currentPageItem() {
        return pageItemForTab(controller.activeTab)
    }

    function requestDeleteInstance(instanceId, instanceName) {
        pendingDeleteId = String(instanceId || "")
        pendingDeleteName = String(instanceName || "未命名网络")
        if (pendingDeleteId.length > 0) {
            deleteConfirmPopup.open()
        }
    }

    function openVpnPortal(instanceId) {
        const targetId = String(instanceId || controller.selectedInstanceId || "")
        pendingVpnInstanceId = targetId
        pendingVpnSummary = null
        if (!vpnPortalLoader.active) {
            vpnPortalLoader.active = true
        } else if (vpnPortalLoader.item && typeof vpnPortalLoader.item.openForInstance === "function") {
            vpnPortalLoader.item.openForInstance(targetId)
        }
    }

    onClosing: (close) => {
        if (!controller.standaloneMode && !controller.shuttingDown) {
            close.accepted = false
            controller.hideWindow()
        }
    }

    Timer {
        id: toastTimer
        interval: 3000
        repeat: false
        onTriggered: mainWindow.toastVisible = false
    }

    Connections {
        target: controller
        function onStatusChanged() {
            const msg = String(controller.statusMessage || "").trim()
            if (msg.length === 0 || msg === "就绪") {
                return
            }
            mainWindow.toastText = msg
            mainWindow.toastIsError = Boolean(controller.statusError)
            mainWindow.toastVisible = true
            toastTimer.restart()
        }
        function onActiveTabChanged() {
            const prev = mainWindow.lastActiveTab
            const cur = controller.activeTab
            if (prev !== cur) {
                const oldItem = mainWindow.pageItemForTab(prev)
                if (oldItem && typeof oldItem.handleEscape === "function") {
                    oldItem.handleEscape()
                }
                mainWindow.lastActiveTab = cur
            }
            mainWindow.markTabLoaded(cur)
            if (controller.dialogOpen
                    && !deleteConfirmPopup.visible
                    && !(vpnPortalLoader.item && vpnPortalLoader.item.visible)) {
                controller.setDialogOpen(false)
            }
        }
        function onVpnPortalReady(summary) {
            if (vpnPortalLoader.active && vpnPortalLoader.item) {
                vpnPortalLoader.item.summary = summary || ({})
                vpnPortalLoader.item.loading = false
            } else {
                mainWindow.pendingVpnInstanceId = String(controller.selectedInstanceId || "")
                mainWindow.pendingVpnSummary = summary || ({})
                vpnPortalLoader.active = true
            }
        }
    }

    Shortcut {
        sequence: "F5"
        enabled: mainWindow.visible && !controller.busy && !controller.dialogOpen
        onActivated: controller.refreshNow()
    }

    Shortcut {
        sequence: "Ctrl+F"
        enabled: mainWindow.visible && !controller.dialogOpen
        onActivated: {
            const curItem = mainWindow.currentPageItem()
            if (curItem && typeof curItem.focusSearch === "function") {
                curItem.focusSearch()
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: mainWindow.visible
        onActivated: {
            if (mainWindow.toastVisible) {
                mainWindow.toastVisible = false
            }
            if (deleteConfirmPopup.visible) {
                deleteConfirmPopup.close()
                return
            }
            const curItem = mainWindow.currentPageItem()
            if (curItem && typeof curItem.handleEscape === "function") {
                curItem.handleEscape()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // Left Collapsible 6-Tab Navigation Rail (168px expanded / 52px collapsed)
        // =====================================================================
        Rectangle {
            id: sidebar
            readonly property int targetWidth: mainWindow.sidebarCollapsed ? 52 : 168
            Layout.preferredWidth: targetWidth
            Layout.minimumWidth: targetWidth
            Layout.maximumWidth: targetWidth
            Layout.fillHeight: true
            color: theme.sidebarBackground

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: 16
                anchors.bottomMargin: 14
                anchors.leftMargin: mainWindow.sidebarCollapsed ? 6 : 10
                anchors.rightMargin: mainWindow.sidebarCollapsed ? 6 : 10
                spacing: 4

                Repeater {
                    model: mainWindow.navItems
                    delegate: Rectangle {
                        id: navBtn
                        required property var modelData
                        required property int index
                        readonly property bool selected: controller.activeTab === index
                        readonly property color activeTone: modelData.isMesh ? theme.meshAccent : theme.accent

                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        radius: theme.rounded ? 11 : 0
                        color: selected
                            ? (theme.dark ? theme.surface : "#FFFFFF")
                            : (navMouse.containsMouse ? theme.hover : "transparent")
                        border.width: selected ? 1 : 0
                        border.color: selected ? theme.cardBorder : "transparent"
                        Behavior on color { ColorAnimation { duration: 90 } }

                        // Left active accent indicator (Ocean Blue / Emerald Teal for Mesh)
                        Rectangle {
                            visible: navBtn.selected
                            width: 3
                            height: 18
                            radius: 1.5
                            color: navBtn.activeTone
                            anchors.left: parent.left
                            anchors.leftMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: mainWindow.sidebarCollapsed ? 0 : 13
                            anchors.rightMargin: mainWindow.sidebarCollapsed ? 0 : 10
                            spacing: 10

                            Item {
                                Layout.fillWidth: mainWindow.sidebarCollapsed
                                Layout.preferredWidth: mainWindow.sidebarCollapsed ? 40 : 20
                                Layout.preferredHeight: 20

                                NetIcon {
                                    anchors.centerIn: parent
                                    name: navBtn.selected ? navBtn.modelData.fillIcon : navBtn.modelData.icon
                                    size: 17
                                    strokeWidth: 1.9
                                    color: navBtn.selected ? navBtn.activeTone : theme.subtext
                                }
                            }

                            Text {
                                visible: !mainWindow.sidebarCollapsed
                                Layout.fillWidth: true
                                text: navBtn.modelData.title
                                color: navBtn.selected ? theme.text : theme.subtext
                                font.pixelSize: theme.fontSizeBody
                                font.weight: navBtn.selected ? Font.Bold : Font.Normal
                                elide: Text.ElideRight
                            }
                        }

                        ToolTip.visible: mainWindow.sidebarCollapsed && navMouse.containsMouse
                        ToolTip.text: navBtn.modelData.title
                        ToolTip.delay: 350

                        MouseArea {
                            id: navMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: controller.openPage(navBtn.index)
                        }
                    }
                }

                Item { Layout.fillHeight: true }

                // Bottom-left collapse toggle button
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: mainWindow.sidebarCollapsed ? 3 : 4

                    UiControls.NetIconButton {
                        iconName: "collapse"
                        iconSize: 16
                        iconStrokeWidth: 1.9
                        buttonSize: 34
                        iconColor: theme.subtext
                        tooltipText: mainWindow.sidebarCollapsed ? "展开侧栏" : "收起侧栏"
                        onClicked: mainWindow.sidebarCollapsed = !mainWindow.sidebarCollapsed
                    }

                    Item {
                        visible: !mainWindow.sidebarCollapsed
                        Layout.fillWidth: true
                    }
                }
            }
        }

        // Single 1px hairline divider between sidebar and workspace
        Rectangle {
            Layout.preferredWidth: 1
            Layout.fillHeight: true
            color: theme.hairline
        }

        // =====================================================================
        // Right Main Workspace (Conditional Legacy Warning + Single-Page Loader)
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Conditional 32px light warning strip ONLY when legacy plugin process is running
                Rectangle {
                    visible: mainWindow.legacyConflictActive
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? 32 : 0
                    color: theme.withAlpha(theme.delayWarn, theme.dark ? 0.18 : 0.12)

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 18
                        anchors.rightMargin: 12
                        spacing: 8

                        NetIcon {
                            name: "warning"
                            size: 14
                            color: theme.delayWarn
                        }

                        Text {
                            Layout.fillWidth: true
                            text: mainWindow.legacyConflictText
                            color: theme.text
                            font.pixelSize: theme.fontSizeCaption
                            elide: Text.ElideRight
                        }

                        UiControls.NetButton {
                            compact: true
                            subtleStyle: true
                            implicitHeight: 24
                            text: "前往迁移"
                            onClicked: controller.openPage(5, "migration")
                        }

                        UiControls.NetIconButton {
                            iconName: "close"
                            iconSize: 13
                            buttonSize: 24
                            iconColor: theme.subtext
                            tooltipText: "忽略提示"
                            onClicked: mainWindow.legacyBannerDismissed = true
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    Loader {
                        id: tabLoader0
                        anchors.fill: parent
                        active: mainWindow.tabLoaded0
                        visible: controller.activeTab === 0
                        source: "qrc:/net/qml/DashboardView.qml"
                    }

                    Loader {
                        id: tabLoader1
                        anchors.fill: parent
                        active: mainWindow.tabLoaded1
                        visible: controller.activeTab === 1
                        source: "qrc:/net/qml/ProxiesView.qml"
                    }

                    Loader {
                        id: tabLoader2
                        anchors.fill: parent
                        active: mainWindow.tabLoaded2
                        visible: controller.activeTab === 2
                        source: "qrc:/net/qml/MeshView.qml"
                    }

                    Loader {
                        id: tabLoader3
                        anchors.fill: parent
                        active: mainWindow.tabLoaded3
                        visible: controller.activeTab === 3
                        source: "qrc:/net/qml/ProfilesView.qml"
                    }

                    Loader {
                        id: tabLoader4
                        anchors.fill: parent
                        active: mainWindow.tabLoaded4
                        visible: controller.activeTab === 4
                        source: "qrc:/net/qml/ConnectionsView.qml"
                    }

                    Loader {
                        id: tabLoader5
                        anchors.fill: parent
                        active: mainWindow.tabLoaded5
                        visible: controller.activeTab === 5
                        source: "qrc:/net/qml/ToolsView.qml"
                    }
                }
            }

            // Bottom-Center Transient Toast Pill (auto-dismisses after 3s)
            UiControls.NetCard {
                id: toastCard
                visible: mainWindow.toastVisible && mainWindow.toastText.length > 0
                elevated: true
                customRadius: 18
                color: mainWindow.toastIsError ? theme.delayBad : theme.surface
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 18
                width: Math.min(Math.max(160, toastRow.implicitWidth + 28), Math.max(220, parent.width - 48))
                height: 36

                RowLayout {
                    id: toastRow
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, toastCard.width - 24)
                    spacing: 8

                    Rectangle {
                        Layout.preferredWidth: 6
                        Layout.preferredHeight: 6
                        radius: 3
                        color: mainWindow.toastIsError ? "#FFFFFF" : theme.delayGood
                    }

                    Text {
                        Layout.fillWidth: true
                        text: mainWindow.toastText
                        color: mainWindow.toastIsError ? "#FFFFFF" : theme.text
                        font.pixelSize: theme.fontSizeSmall
                        font.weight: Font.Normal
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: mainWindow.toastVisible = false
                }
            }
        }
    }

    // =========================================================================
    // On-Demand VpnPortalDialog Loader (Zero Startup RAM Overhead)
    // =========================================================================
    Loader {
        id: vpnPortalLoader
        active: false
        source: "qrc:/net/qml/VpnPortalDialog.qml"

        onLoaded: {
            if (!item) return
            if (mainWindow.pendingVpnSummary !== null) {
                item.targetInstanceId = mainWindow.pendingVpnInstanceId
                item.summary = mainWindow.pendingVpnSummary
                item.loading = false
                item.open()
                mainWindow.pendingVpnSummary = null
            } else if (typeof item.openForInstance === "function") {
                item.openForInstance(mainWindow.pendingVpnInstanceId)
            }
        }

        Connections {
            target: vpnPortalLoader.item
            ignoreUnknownSignals: true
            function onClosed() {
                Qt.callLater(function() {
                    if (!vpnPortalLoader.item || !vpnPortalLoader.item.visible) {
                        vpnPortalLoader.active = false
                    }
                })
            }
        }
    }

    // =========================================================================
    // Mesh Instance Delete Confirmation Popup
    // =========================================================================
    Popup {
        id: deleteConfirmPopup
        modal: true
        focus: true
        padding: 20
        anchors.centerIn: Overlay.overlay
        width: Math.max(320, Math.min(400, Overlay.overlay ? Overlay.overlay.width - 48 : 400))
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        onOpened: controller.setDialogOpen(true)
        onClosed: controller.setDialogOpen(false)

        Overlay.modal: Rectangle {
            color: theme.withAlpha("#000000", theme.dark ? 0.50 : 0.25)
        }

        background: UiControls.NetCard {
            elevated: true
            customRadius: 20
            color: theme.surface
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: "确认删除组网实例"
                    color: theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                }

                UiControls.NetCloseButton {
                    onClicked: deleteConfirmPopup.close()
                }
            }

            Text {
                Layout.fillWidth: true
                text: "确定删除「" + mainWindow.pendingDeleteName + "」？若正在运行将先停止再移除配置。"
                color: theme.subtext
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                UiControls.NetButton {
                    text: "取消"
                    onClicked: deleteConfirmPopup.close()
                }

                UiControls.NetButton {
                    dangerStyle: true
                    text: "删除"
                    onClicked: {
                        const targetId = mainWindow.pendingDeleteId
                        deleteConfirmPopup.close()
                        if (targetId.length > 0) {
                            controller.deleteNetwork(targetId)
                        }
                    }
                }
            }
        }
    }
}
