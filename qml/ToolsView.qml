import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: toolsRoot

    Component.onDestruction: controller.setDialogOpen(false)

    // "" | "scene" | "network" | "remote" | "migration" | "logs"
    readonly property string subpage: String(controller.toolsSubpage || "")

    // Shared UI state for header segmented bar on logs subpage
    property int logsTabIndex: 0 // 0 = 代理日志, 1 = 组网事件
    property var lastMigrationReport: null

    readonly property var legacyInfo: controller.legacyDetection || ({})
    readonly property bool remoteStandbyConfigured: controller.remoteMode && controller.meshStandby && !controller.remoteConnected

    function handleEscape() {
        if (networkLoader.item && typeof networkLoader.item.handleEscape === "function" && networkLoader.item.handleEscape()) {
            return true
        }
        if (toolsRoot.subpage.length > 0) {
            controller.toolsSubpage = ""
            return true
        }
        return false
    }

    function subpageTitle() {
        if (subpage === "scene") return "统一智能场景与锚点"
        if (subpage === "network") return "代理内核与双子进程管理"
        if (subpage === "remote") return "远程配置服务器与 VPN Portal"
        if (subpage === "migration") return "旧版独立插件一键无损迁移"
        if (subpage === "logs") return "日志与事件"
        return "工具"
    }

    function remoteStatusSummary() {
        if (controller.remoteConnected) return "已连接云端托管"
        if (remoteStandbyConfigured) return "已配置 · 内网待机"
        return "未连接"
    }

    function openVpnPortalEntry() {
        if (typeof mainWindow !== "undefined" && mainWindow && typeof mainWindow.openVpnPortal === "function") {
            mainWindow.openVpnPortal(controller.selectedInstanceId)
        }
    }

    function legacySummaryBadgeText() {
        if (legacyInfo.alreadyMigrated) return "已迁移"
        const total = Number(legacyInfo.totalLegacyItems || 0)
        if (legacyInfo.anyLegacyFound) {
            return total > 0 ? ("发现 " + total + " 项旧数据") : "发现旧版配置"
        }
        return "无待导入数据"
    }

    function formatMb(val) {
        const n = Number(val)
        if (!isFinite(n) || n <= 0) return "0.0 MB"
        return n.toFixed(1) + " MB"
    }

    Connections {
        target: controller
        function onLegacyMigrationCompleted(report) {
            toolsRoot.lastMigrationReport = report || null
        }
    }

    component ToolMenuRow: Item {
        id: menuRow
        property string iconName: ""
        property color iconColor: theme.subtext
        property string titleText: ""
        property string summaryText: ""
        property color summaryColor: theme.subtext
        property bool showChevron: true
        property bool clickable: true
        signal clicked()

        implicitHeight: 50

        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            anchors.topMargin: 3
            anchors.bottomMargin: 3
            radius: theme.rounded ? 12 : 0
            color: menuRow.clickable && rowMouse.containsMouse ? theme.hover : "transparent"
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 12

            NetIcon {
                name: menuRow.iconName
                size: 18
                color: menuRow.iconColor
            }

            Text {
                Layout.fillWidth: true
                text: menuRow.titleText
                color: theme.text
                font.pixelSize: theme.fontSizeBody
                elide: Text.ElideRight
            }

            Text {
                visible: menuRow.summaryText.length > 0
                Layout.maximumWidth: Math.max(160, menuRow.width * 0.45)
                text: menuRow.summaryText
                color: menuRow.summaryColor
                font.pixelSize: theme.fontSizeSmall
                elide: Text.ElideRight
            }

            NetIcon {
                visible: menuRow.showChevron
                name: "chevron_right"
                size: 15
                color: theme.faint
            }
        }

        MouseArea {
            id: rowMouse
            anchors.fill: parent
            hoverEnabled: menuRow.clickable
            cursorShape: menuRow.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
            enabled: menuRow.clickable
            onClicked: menuRow.clicked()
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

                UiControls.NetIconButton {
                    visible: toolsRoot.subpage.length > 0
                    iconName: "chevron_left"
                    tonal: true
                    buttonSize: 32
                    iconSize: 16
                    tooltip: "返回"
                    onClicked: controller.toolsSubpage = ""
                }

                Text {
                    text: toolsRoot.subpageTitle()
                    color: theme.text
                    font.pixelSize: theme.fontSizeTitle
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Item { Layout.fillWidth: true }

                // Scene subpage actions
                UiControls.NetButton {
                    visible: toolsRoot.subpage === "scene"
                    tonalStyle: true
                    compact: true
                    text: controller.sceneProbing ? "探测中…" : "立即探测"
                    enabled: !controller.busy && !controller.sceneProbing
                    onClicked: controller.triggerSceneCheckNow(true)
                }

                UiControls.NetButton {
                    visible: toolsRoot.subpage === "scene"
                    primaryStyle: true
                    compact: true
                    text: "保存"
                    enabled: !controller.busy
                    onClicked: {
                        if (sceneLoader.item && typeof sceneLoader.item.saveNow === "function") {
                            sceneLoader.item.saveNow()
                        }
                    }
                }

                // Network subpage actions
                UiControls.NetButton {
                    visible: toolsRoot.subpage === "network"
                    primaryStyle: true
                    compact: true
                    text: "保存设置"
                    enabled: !controller.busy
                    onClicked: {
                        if (networkLoader.item && typeof networkLoader.item.saveNow === "function") {
                            networkLoader.item.saveNow()
                        }
                    }
                }

                // Remote subpage actions
                UiControls.NetButton {
                    visible: toolsRoot.subpage === "remote" && controller.remoteConnected
                    dangerStyle: true
                    compact: true
                    text: "断开"
                    enabled: !controller.busy
                    onClicked: controller.stopRemoteServer()
                }

                UiControls.NetButton {
                    visible: toolsRoot.subpage === "remote"
                    meshStyle: true
                    compact: true
                    text: "保存并连接"
                    enabled: !controller.busy
                    onClicked: {
                        if (remoteLoader.item && typeof remoteLoader.item.connectRemote === "function") {
                            remoteLoader.item.connectRemote()
                        }
                    }
                }

                // Migration subpage actions
                UiControls.NetButton {
                    visible: toolsRoot.subpage === "migration"
                    tonalStyle: true
                    compact: true
                    iconName: "refresh"
                    text: "重新扫描与冲突检测"
                    enabled: !controller.busy
                    onClicked: controller.detectLegacyPluginsNow(true)
                }

                // Logs subpage actions
                UiControls.NetSegmentedBar {
                    visible: toolsRoot.subpage === "logs"
                    Layout.preferredWidth: 196
                    compact: true
                    surfacePill: true
                    items: ["代理日志", "组网事件"]
                    currentIndex: toolsRoot.logsTabIndex
                    activeColor: toolsRoot.logsTabIndex === 1 ? theme.meshAccent : theme.accentFill
                    activeTextColor: toolsRoot.logsTabIndex === 1 ? theme.meshAccentText : theme.accentText
                    onActivated: (idx) => { toolsRoot.logsTabIndex = Number(idx) }
                }

                UiControls.NetIconButton {
                    visible: toolsRoot.subpage === "logs" && toolsRoot.logsTabIndex === 0
                    iconName: "trash"
                    tonal: true
                    dangerStyle: true
                    tooltip: "清空代理日志"
                    enabled: controller.logModel.count > 0
                    onClicked: controller.clearLogs()
                }

                UiControls.NetIconButton {
                    visible: toolsRoot.subpage === "logs" && toolsRoot.logsTabIndex === 1
                    iconName: "refresh"
                    tonal: true
                    tooltip: "刷新组网事件"
                    enabled: !controller.busy
                    onClicked: controller.refreshNow()
                }
            }
        }

        // =====================================================================
        // Content Stack: Root Page (Direct) + 5 On-Demand Lazy Subpage Loaders
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // -----------------------------------------------------------------
            // 1. Tools Root Page (subpage === "") — Ultra-lightweight 2 cards
            // -----------------------------------------------------------------
            ScrollView {
                id: homeScroll
                visible: toolsRoot.subpage === ""
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                Item {
                    width: homeScroll.availableWidth
                    implicitHeight: homeCol.implicitHeight + 24

                    ColumnLayout {
                        id: homeCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 22
                        anchors.rightMargin: 22
                        anchors.topMargin: 4
                        spacing: 18

                        // Group 1: 智能协同引擎
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                Layout.leftMargin: 6
                                text: "智能协同引擎"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }

                            UiControls.NetCard {
                                Layout.fillWidth: true
                                elevated: true
                                customRadius: 20
                                implicitHeight: grp1Col.implicitHeight

                                ColumnLayout {
                                    id: grp1Col
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    spacing: 0

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "shield"
                                        iconColor: theme.accent
                                        titleText: "统一智能场景与锚点"
                                        summaryText: (controller.sceneLabel || "自动") + " · " + (controller.proxyTierLabel || "待机")
                                        summaryColor: theme.accent
                                        onClicked: controller.toolsSubpage = "scene"
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    Item {
                                        Layout.fillWidth: true
                                        implicitHeight: 54

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 16
                                            anchors.rightMargin: 16
                                            spacing: 12

                                            NetIcon { name: "layers"; size: 18; color: theme.meshAccent }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 1
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: "路由防冲突自动同步"
                                                    color: theme.text
                                                    font.pixelSize: theme.fontSizeBody
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: controller.dynamicMeshCidrs.length > 0
                                                        ? ("已动态同步 " + controller.dynamicMeshCidrs.length + " 条组网网段免走代理")
                                                        : "自动汇总 EasyTier 虚拟网段与子网代理注入 Mihomo 排除"
                                                    color: theme.subtext
                                                    font.pixelSize: theme.fontSizeCaption
                                                    elide: Text.ElideRight
                                                }
                                            }

                                            UiControls.NetSwitch {
                                                id: autoSyncSw
                                                activeColor: theme.meshAccent
                                                enabled: !controller.busy
                                                onToggled: controller.setAutoSyncMeshRoutes(checked)
                                                Binding {
                                                    target: autoSyncSw
                                                    property: "checked"
                                                    value: controller.autoSyncMeshRoutes
                                                }
                                            }
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "layers"
                                        iconColor: theme.accent
                                        titleText: "代理内核与双子进程管理"
                                        summaryText: "总内存 " + toolsRoot.formatMb(controller.totalMemoryMb)
                                        onClicked: controller.toolsSubpage = "network"
                                    }
                                }
                            }
                        }

                        // Group 2: 组网托管与迁移
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                Layout.leftMargin: 6
                                text: "组网托管与迁移"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }

                            UiControls.NetCard {
                                Layout.fillWidth: true
                                elevated: true
                                customRadius: 20
                                implicitHeight: grp2Col.implicitHeight

                                ColumnLayout {
                                    id: grp2Col
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    spacing: 0

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "server"
                                        iconColor: theme.meshAccent
                                        titleText: "远程配置服务器与 VPN Portal"
                                        summaryText: toolsRoot.remoteStatusSummary()
                                        summaryColor: (controller.remoteConnected || toolsRoot.remoteStandbyConfigured)
                                            ? theme.meshAccent
                                            : theme.subtext
                                        onClicked: controller.toolsSubpage = "remote"
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "import"
                                        iconColor: theme.accent
                                        titleText: "从旧版独立插件一键导入数据"
                                        summaryText: toolsRoot.legacySummaryBadgeText()
                                        summaryColor: toolsRoot.legacyInfo.anyLegacyFound && !toolsRoot.legacyInfo.alreadyMigrated
                                            ? theme.accent
                                            : theme.subtext
                                        onClicked: controller.toolsSubpage = "migration"
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "log"
                                        titleText: "统一运行日志与组网事件"
                                        summaryText: controller.logModel.count + " 日志 · " + controller.eventModel.count + " 事件"
                                        onClicked: controller.toolsSubpage = "logs"
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    Item {
                                        Layout.fillWidth: true
                                        implicitHeight: 50

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 16
                                            anchors.rightMargin: 16
                                            spacing: 12

                                            NetIcon { name: "bolt"; size: 18; color: theme.subtext }

                                            Text {
                                                Layout.fillWidth: true
                                                text: "启动时自动运行智能协同引擎"
                                                color: theme.text
                                                font.pixelSize: theme.fontSizeBody
                                                elide: Text.ElideRight
                                            }

                                            UiControls.NetSwitch {
                                                id: autoStartSavedSw
                                                enabled: !controller.busy
                                                onToggled: controller.setAutoStartSaved(checked)
                                                Binding {
                                                    target: autoStartSavedSw
                                                    property: "checked"
                                                    value: controller.autoStartSaved
                                                }
                                            }
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "refresh"
                                        titleText: "刷新 Windows DNS 缓存"
                                        summaryText: "立即执行"
                                        showChevron: false
                                        onClicked: controller.flushDnsCache()
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "folder"
                                        titleText: "打开数据目录"
                                        summaryText: "浏览"
                                        showChevron: false
                                        onClicked: controller.openDataDir()
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.leftMargin: 46; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                    ToolMenuRow {
                                        Layout.fillWidth: true
                                        iconName: "info"
                                        titleText: "关于（Win顺 智能网络 v" + controller.appVersion + "）"
                                        summaryText: (controller.proxyCoreVersion || "Mihomo")
                                            + " · " + (controller.meshCoreVersion || "EasyTier")
                                            + " · " + (controller.isElevated ? "管理员" : "标准权限")
                                        showChevron: false
                                        onClicked: controller.copyText(controller.dataDirPath)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // 2..6 On-Demand Subpage Loaders (0 Objects Built on Root Open)
            // -----------------------------------------------------------------
            Loader {
                id: sceneLoader
                anchors.fill: parent
                active: toolsRoot.subpage === "scene"
                visible: active
                sourceComponent: sceneSubpageComp
            }

            Loader {
                id: networkLoader
                anchors.fill: parent
                active: toolsRoot.subpage === "network"
                visible: active
                sourceComponent: networkSubpageComp
            }

            Loader {
                id: remoteLoader
                anchors.fill: parent
                active: toolsRoot.subpage === "remote"
                visible: active
                sourceComponent: remoteSubpageComp
            }

            Loader {
                id: migrationLoader
                anchors.fill: parent
                active: toolsRoot.subpage === "migration"
                visible: active
                sourceComponent: migrationSubpageComp
            }

            Loader {
                id: logsLoader
                anchors.fill: parent
                active: toolsRoot.subpage === "logs"
                visible: active
                sourceComponent: logsSubpageComp
            }
        }
    }

    // =========================================================================
    // Subpage Component 1: Unified Scene & Anchors ("scene")
    // =========================================================================
    Component {
        id: sceneSubpageComp

        ScrollView {
            id: sceneScroll
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

            property bool sceneEnabledVal: true
            property bool autoSyncVal: true
            property string l2RelayModeVal: "tun"
            property var anchorsList: []
            property int anchorSecretFocusCount: 0
            property bool sceneAdvancedExpanded: false

            readonly property var netInfo: controller.detectedNetworkInfo || ({})
            readonly property var netInterfaces: Array.isArray(netInfo.interfaces) ? netInfo.interfaces : []
            readonly property var netProbes: Array.isArray(controller.anchorProbeResults) && controller.anchorProbeResults.length > 0
                ? controller.anchorProbeResults
                : (Array.isArray(netInfo.probes) ? netInfo.probes : [])

            function cloneAnchors(rawList) {
                const out = []
                if (!Array.isArray(rawList)) return out
                for (let i = 0; i < rawList.length; ++i) {
                    const a = rawList[i] || ({})
                    out.push({
                        name: String(a.name || ""),
                        host: String(a.host || ""),
                        proxyPort: Number(a.proxyPort || 7890),
                        apiPort: Number(a.apiPort || 9090),
                        apiSecret: String(a.apiSecret || ""),
                        gatewayMac: String(a.gatewayMac || ""),
                        ssid: String(a.ssid || ""),
                        enabled: a.enabled !== undefined ? Boolean(a.enabled) : true
                    })
                }
                return out
            }

            function syncFromController() {
                const cfg = controller.sceneSettings || ({})
                sceneEnabledVal = cfg.enabled !== undefined ? Boolean(cfg.enabled) : true
                autoSyncVal = cfg.autoSyncMeshRoutes !== undefined ? Boolean(cfg.autoSyncMeshRoutes) : true
                l2RelayModeVal = String(cfg.l2RelayMode || "tun")
                anchorsList = cloneAnchors(cfg.anchors)
                sceneTimeoutField.text = String(cfg.probeTimeoutMs !== undefined ? cfg.probeTimeoutMs : 1000)
                sceneDebounceField.text = String(cfg.debounceMs !== undefined ? cfg.debounceMs : 1500)
                trustedMacsArea.text = String(cfg.trustedGatewayMacsText || "")
                trustedSsidsArea.text = String(cfg.trustedSsidsText || "")
                extraProbesArea.text = String(cfg.extraProbeTargetsText || "")
            }

            function saveNow() {
                const tMs = parseInt(sceneTimeoutField.text.trim(), 10)
                const dMs = parseInt(sceneDebounceField.text.trim(), 10)
                controller.saveSceneSettings({
                    enabled: sceneEnabledVal,
                    autoSyncMeshRoutes: autoSyncVal,
                    globalOverride: String(controller.sceneOverride || "auto"),
                    l2RelayMode: l2RelayModeVal,
                    probeTimeoutMs: isNaN(tMs) ? 1000 : tMs,
                    debounceMs: isNaN(dMs) ? 1500 : dMs,
                    anchors: cloneAnchors(anchorsList),
                    trustedGatewayMacsText: trustedMacsArea.text,
                    trustedSsidsText: trustedSsidsArea.text,
                    extraProbeTargetsText: extraProbesArea.text
                })
            }

            function addAnchor() {
                const host = newAnchorHost.text.trim()
                if (host.length === 0) return
                const name = newAnchorName.text.trim() || host
                const pPort = parseInt(newAnchorProxyPort.text.trim(), 10)
                const aPort = parseInt(newAnchorApiPort.text.trim(), 10)
                const next = cloneAnchors(anchorsList)
                next.push({
                    name: name,
                    host: host,
                    proxyPort: isNaN(pPort) ? 7890 : pPort,
                    apiPort: isNaN(aPort) ? 9090 : aPort,
                    apiSecret: newAnchorSecret.text.trim(),
                    gatewayMac: "",
                    ssid: "",
                    enabled: true
                })
                anchorsList = next
                newAnchorName.text = ""
                newAnchorHost.text = ""
                newAnchorProxyPort.text = "7890"
                newAnchorApiPort.text = "9090"
                newAnchorSecret.text = ""
                saveNow()
            }

            function setAnchorSecretDraft(idx, secretText) {
                if (idx >= 0 && idx < anchorsList.length) {
                    anchorsList[idx].apiSecret = String(secretText || "")
                }
            }

            function updateAnchorSecret(idx, secretText) {
                const next = cloneAnchors(anchorsList)
                if (idx >= 0 && idx < next.length) {
                    next[idx].apiSecret = String(secretText || "").trim()
                    anchorsList = next
                    saveNow()
                }
            }

            function toggleAnchorEnabled(idx, val) {
                const next = cloneAnchors(anchorsList)
                if (idx >= 0 && idx < next.length) {
                    next[idx].enabled = val
                    anchorsList = next
                    saveNow()
                }
            }

            function removeAnchor(idx) {
                const next = []
                for (let i = 0; i < anchorsList.length; ++i) {
                    if (i !== idx) next.push(anchorsList[i])
                }
                anchorsList = next
                saveNow()
            }

            Component.onCompleted: syncFromController()

            Connections {
                target: controller
                function onSceneChanged() {
                    if (!sceneTimeoutField.activeFocus && !sceneDebounceField.activeFocus
                        && !newAnchorName.activeFocus && !newAnchorHost.activeFocus
                        && !newAnchorProxyPort.activeFocus && !newAnchorApiPort.activeFocus
                        && !newAnchorSecret.activeFocus && sceneScroll.anchorSecretFocusCount <= 0
                        && !trustedMacsArea.fieldActiveFocus && !trustedSsidsArea.fieldActiveFocus
                        && !extraProbesArea.fieldActiveFocus) {
                        sceneScroll.syncFromController()
                    }
                }
            }

            Item {
                width: sceneScroll.availableWidth
                implicitHeight: sceneCol.implicitHeight + 28

                ColumnLayout {
                    id: sceneCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 22
                    anchors.rightMargin: 22
                    anchors.topMargin: 4
                    spacing: 16

                    // Card 1: Scene Engine Policy & Global Override
                    UiControls.NetCard {
                        Layout.fillWidth: true
                        elevated: true
                        customRadius: 20
                        implicitHeight: scenePolicyCol.implicitHeight

                        ColumnLayout {
                            id: scenePolicyCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            spacing: 0

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 56
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        RowLayout {
                                            spacing: 10
                                            Text {
                                                text: "启用统一场景引擎"
                                                color: theme.text
                                                font.pixelSize: theme.fontSizeBody
                                                font.weight: Font.Bold
                                            }
                                            UiControls.NetBadge {
                                                text: (controller.sceneLabel || "自动") + " · " + (controller.proxyTier || "L3")
                                                tone: "accent"
                                                showDot: true
                                                compact: true
                                            }
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: controller.sceneReason || "一套家/公司锚点同时编排代理层级与组网启停"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            elide: Text.ElideRight
                                        }
                                    }

                                    UiControls.NetSwitch {
                                        id: sceneEnabledSw
                                        onToggled: sceneScroll.sceneEnabledVal = checked
                                        Binding { target: sceneEnabledSw; property: "checked"; value: sceneScroll.sceneEnabledVal }
                                    }
                                }
                            }

                            Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 54
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    spacing: 12

                                    Text {
                                        Layout.fillWidth: true
                                        text: "全局模式覆写"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                    }

                                    UiControls.NetSegmentedBar {
                                        compact: true
                                        surfacePill: true
                                        currentValue: String(controller.sceneOverride || "auto")
                                        options: [
                                            { value: "auto", label: "全自动" },
                                            { value: "proxy_only", label: "仅代理" },
                                            { value: "mesh_only", label: "仅组网" },
                                            { value: "standby", label: "双待机" }
                                        ]
                                        onActivated: (val) => controller.setSceneOverride(String(val))
                                    }
                                }
                            }

                            Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 52
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    spacing: 12

                                    Text {
                                        Layout.fillWidth: true
                                        text: "L2 同网段旁路由接力方式"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                    }

                                    UiControls.NetSegmentedBar {
                                        compact: true
                                        surfacePill: true
                                        currentValue: sceneScroll.l2RelayModeVal
                                        options: [
                                            { value: "tun", label: "轻量 TUN" },
                                            { value: "system_proxy", label: "系统代理" }
                                        ]
                                        onActivated: (val) => { sceneScroll.l2RelayModeVal = String(val) }
                                    }
                                }
                            }

                            Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 52
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        text: "探测超时 / 切换防抖 (ms)"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                    }

                                    UiControls.NetTextField {
                                        id: sceneTimeoutField
                                        Layout.preferredWidth: 82
                                        placeholderText: "1000"
                                    }

                                    Text { text: "/"; color: theme.faint; font.pixelSize: theme.fontSizeSmall }

                                    UiControls.NetTextField {
                                        id: sceneDebounceField
                                        Layout.preferredWidth: 82
                                        placeholderText: "1500"
                                    }
                                }
                            }
                        }
                    }

                    // Card 2: Unified Home / Office Anchors
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 6
                            Layout.rightMargin: 6
                            Text {
                                text: "信任旁路由锚点（家 / 公司统一编排）"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }
                            Text {
                                text: String(sceneScroll.anchorsList.length)
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                            }
                            Item { Layout.fillWidth: true }
                        }

                        UiControls.NetCard {
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: anchorsCol.implicitHeight

                            ColumnLayout {
                                id: anchorsCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: 0

                                Repeater {
                                    model: sceneScroll.anchorsList
                                    delegate: ColumnLayout {
                                        required property var modelData
                                        required property int index
                                        readonly property bool hasSecret: String(modelData.apiSecret || "").length > 0
                                        Layout.fillWidth: true
                                        spacing: 0

                                        Item {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 50

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 16
                                                anchors.rightMargin: 12
                                                spacing: 8

                                                UiControls.NetCheckBox {
                                                    checked: Boolean(modelData.enabled)
                                                    onToggled: sceneScroll.toggleAnchorEnabled(index, checked)
                                                }

                                                Text {
                                                    Layout.preferredWidth: 100
                                                    text: String(modelData.name || "未命名")
                                                    color: theme.text
                                                    font.pixelSize: theme.fontSizeBody
                                                    font.weight: Font.Bold
                                                    elide: Text.ElideRight
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: String(modelData.host || "")
                                                        + ":" + Number(modelData.proxyPort || 7890)
                                                        + " / :" + Number(modelData.apiPort || 9090)
                                                    color: theme.subtext
                                                    font.pixelSize: theme.fontSizeCaption
                                                    elide: Text.ElideRight
                                                }

                                                UiControls.NetTextField {
                                                    id: anchorSecretField
                                                    Layout.preferredWidth: 132
                                                    implicitHeight: 30
                                                    echoMode: TextInput.Password
                                                    placeholderText: hasSecret ? "已配 Secret" : "API Secret"
                                                    text: String(modelData.apiSecret || "")
                                                    onTextEdited: sceneScroll.setAnchorSecretDraft(index, anchorSecretField.text)
                                                    onActiveFocusChanged: {
                                                        sceneScroll.anchorSecretFocusCount += activeFocus ? 1 : -1
                                                        if (sceneScroll.anchorSecretFocusCount < 0) sceneScroll.anchorSecretFocusCount = 0
                                                    }
                                                    Keys.onReturnPressed: sceneScroll.updateAnchorSecret(index, anchorSecretField.text)
                                                    Keys.onEnterPressed: sceneScroll.updateAnchorSecret(index, anchorSecretField.text)
                                                }

                                                UiControls.NetIconButton {
                                                    iconName: "check"
                                                    iconColor: theme.accent
                                                    tooltip: "保存密钥"
                                                    enabled: !controller.busy
                                                    onClicked: sceneScroll.updateAnchorSecret(index, anchorSecretField.text)
                                                }

                                                UiControls.NetIconButton {
                                                    iconName: "trash"
                                                    dangerStyle: true
                                                    tooltip: "删除锚点"
                                                    onClicked: sceneScroll.removeAnchor(index)
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.leftMargin: 16
                                            Layout.rightMargin: 16
                                            Layout.preferredHeight: 1
                                            color: theme.hairline
                                        }
                                    }
                                }

                                // Add Anchor Row (narrow-safe for 880px)
                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 54

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 12
                                        spacing: 6

                                        UiControls.NetTextField {
                                            id: newAnchorName
                                            Layout.preferredWidth: 88
                                            placeholderText: "名称"
                                        }
                                        UiControls.NetTextField {
                                            id: newAnchorHost
                                            Layout.fillWidth: true
                                            placeholderText: "旁路由 IP"
                                        }
                                        UiControls.NetTextField {
                                            id: newAnchorProxyPort
                                            Layout.preferredWidth: 58
                                            text: "7890"
                                        }
                                        UiControls.NetTextField {
                                            id: newAnchorApiPort
                                            Layout.preferredWidth: 58
                                            text: "9090"
                                        }
                                        UiControls.NetTextField {
                                            id: newAnchorSecret
                                            Layout.preferredWidth: 108
                                            echoMode: TextInput.Password
                                            placeholderText: "Secret"
                                            Keys.onReturnPressed: sceneScroll.addAnchor()
                                            Keys.onEnterPressed: sceneScroll.addAnchor()
                                        }
                                        UiControls.NetIconButton {
                                            iconName: "plus"
                                            tonal: true
                                            tooltip: "添加锚点"
                                            enabled: newAnchorHost.text.trim().length > 0
                                            onClicked: sceneScroll.addAnchor()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Card 3: Collapsible Physical NICs, Probes & Trusted MAC/SSID
                    UiControls.NetCard {
                        Layout.fillWidth: true
                        elevated: true
                        customRadius: 20
                        implicitHeight: sceneAdvCol.implicitHeight

                        ColumnLayout {
                            id: sceneAdvCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            spacing: 0

                            Item {
                                Layout.fillWidth: true
                                implicitHeight: 50

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 6
                                    anchors.topMargin: 3
                                    anchors.bottomMargin: 3
                                    radius: theme.rounded ? 12 : 0
                                    color: sceneAdvMouse.containsMouse ? theme.hover : "transparent"
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    spacing: 10

                                    NetIcon { name: "wifi"; size: 17; color: theme.subtext }

                                    Text {
                                        Layout.fillWidth: true
                                        text: "物理网卡、探测明细与信任规则"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                        font.weight: Font.Bold
                                    }

                                    Text {
                                        text: "网卡 " + sceneScroll.netInterfaces.length + " · 探测 " + sceneScroll.netProbes.length
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeCaption
                                    }

                                    NetIcon {
                                        name: sceneScroll.sceneAdvancedExpanded ? "chevron_down" : "chevron_right"
                                        size: 15
                                        color: theme.faint
                                    }
                                }

                                MouseArea {
                                    id: sceneAdvMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: sceneScroll.sceneAdvancedExpanded = !sceneScroll.sceneAdvancedExpanded
                                }
                            }

                            ColumnLayout {
                                visible: sceneScroll.sceneAdvancedExpanded
                                Layout.fillWidth: true
                                spacing: 12

                                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 16
                                    Layout.rightMargin: 16
                                    Layout.bottomMargin: 16
                                    spacing: 12

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            text: "当前物理网卡"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: Font.Bold
                                        }
                                        Item { Layout.fillWidth: true }
                                        Text {
                                            text: sceneScroll.netInfo.checkedAt ? String(sceneScroll.netInfo.checkedAt) : ""
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                    }

                                    Text {
                                        visible: sceneScroll.netInterfaces.length === 0
                                        text: "暂无物理网卡记录"
                                        color: theme.faint
                                        font.pixelSize: theme.fontSizeCaption
                                    }

                                    Repeater {
                                        model: sceneScroll.netInterfaces
                                        delegate: Rectangle {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            implicitHeight: 42
                                            radius: theme.rounded ? 10 : 0
                                            color: theme.cardSurface

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 12
                                                anchors.rightMargin: 10
                                                spacing: 8

                                                Text {
                                                    text: String(modelData.friendlyName || "网卡")
                                                    color: modelData.isDefaultRoute ? theme.accent : theme.text
                                                    font.pixelSize: theme.fontSizeSmall
                                                    font.weight: modelData.isDefaultRoute ? Font.Bold : Font.Normal
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: String(modelData.localIpv4 || "-") + "/" + Number(modelData.prefixLength || 24)
                                                        + " · GW " + String(modelData.gatewayIpv4 || "-")
                                                        + (modelData.ssid ? (" · " + String(modelData.ssid)) : "")
                                                    color: theme.subtext
                                                    font.pixelSize: theme.fontSizeCaption
                                                    elide: Text.ElideRight
                                                }

                                                UiControls.NetButton {
                                                    visible: String(modelData.gatewayMac || "").length > 0
                                                    compact: true
                                                    subtleStyle: true
                                                    text: "+ MAC"
                                                    onClicked: controller.addTrustedGatewayMac(String(modelData.gatewayMac))
                                                }

                                                UiControls.NetButton {
                                                    visible: String(modelData.ssid || "").length > 0
                                                    compact: true
                                                    subtleStyle: true
                                                    text: "+ SSID"
                                                    onClicked: controller.addTrustedSsid(String(modelData.ssid))
                                                }
                                            }
                                        }
                                    }

                                    Text {
                                        visible: sceneScroll.netProbes.length > 0
                                        text: "旁路由探测明细"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeCaption
                                        font.weight: Font.Bold
                                    }

                                    Repeater {
                                        model: sceneScroll.netProbes
                                        delegate: Rectangle {
                                            required property var modelData
                                            readonly property bool ok: Boolean(modelData.proxyReachable)
                                            Layout.fillWidth: true
                                            implicitHeight: 36
                                            radius: theme.rounded ? 10 : 0
                                            color: theme.cardSurface

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 12
                                                anchors.rightMargin: 12
                                                spacing: 10

                                                Text {
                                                    Layout.preferredWidth: 112
                                                    text: String(modelData.anchorName || modelData.host || "")
                                                    color: theme.text
                                                    font.pixelSize: theme.fontSizeSmall
                                                    font.weight: Font.Bold
                                                    elide: Text.ElideRight
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: String(modelData.host || "") + ":" + Number(modelData.proxyPort || 7890)
                                                        + (modelData.viaInterface ? (" · " + modelData.viaInterface) : "")
                                                    color: theme.subtext
                                                    font.pixelSize: theme.fontSizeCaption
                                                    elide: Text.ElideRight
                                                }

                                                Text {
                                                    text: modelData.isDefaultGateway
                                                        ? "默认网关"
                                                        : (modelData.sameSubnet ? "同网段" : "跨网段")
                                                    color: modelData.sameSubnet ? theme.accent : theme.faint
                                                    font.pixelSize: theme.fontSizeCaption
                                                }

                                                Text {
                                                    text: ok
                                                        ? ("可达 " + (Number(modelData.latencyMs) >= 0 ? (modelData.latencyMs + "ms") : ""))
                                                        : "不可达"
                                                    color: ok ? theme.delayGood : theme.faint
                                                    font.pixelSize: theme.fontSizeCaption
                                                    font.weight: ok ? Font.Bold : Font.Normal
                                                }
                                            }
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "信任网关 MAC"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextArea {
                                                id: trustedMacsArea
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 74
                                                placeholderText: "AA:BB:CC:DD:EE:FF"
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "信任 Wi-Fi SSID"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextArea {
                                                id: trustedSsidsArea
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 74
                                                placeholderText: "Home-WiFi-5G"
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "额外内网探测目标 (host:port)"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextArea {
                                                id: extraProbesArea
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 74
                                                placeholderText: "192.168.6.100:22"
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
    }

    // =========================================================================
    // Subpage Component 2: Proxy Core & Dual Subprocess Management ("network")
    // =========================================================================
    Component {
        id: networkSubpageComp

        Item {
            id: networkRoot

            property string tunStackVal: "mixed"
            property bool allowLanVal: false
            property bool l3TunVal: true
            property bool l3SysProxyVal: false
            property bool flushDnsVal: true
            property bool easytierCoexistVal: true
            property string customYamlVal: ""

            function handleEscape() {
                if (overrideYamlPopup.visible) {
                    overrideYamlPopup.close()
                    return true
                }
                return false
            }

            function syncFromController() {
                const cfg = controller.proxySettings || ({})
                tunStackVal = String(cfg.tunStack || "mixed")
                allowLanVal = Boolean(cfg.allowLan)
                l3TunVal = cfg.l3TunEnabled !== undefined ? Boolean(cfg.l3TunEnabled) : true
                l3SysProxyVal = Boolean(cfg.l3SystemProxy)
                flushDnsVal = cfg.flushDnsOnSwitch !== undefined ? Boolean(cfg.flushDnsOnSwitch) : true
                easytierCoexistVal = cfg.easytierCoexist !== undefined ? Boolean(cfg.easytierCoexist) : true
                customYamlVal = String(cfg.customOverrideYaml || "")
                mixedPortField.text = String(cfg.mixedPort !== undefined ? cfg.mixedPort : 7890)
                apiPortField.text = String(cfg.apiPort !== undefined ? cfg.apiPort : 19090)
                excludeCidrsArea.text = String(cfg.excludeCidrsText || "")
                bypassProcArea.text = String(cfg.bypassProcessesText || "")
                fakeIpArea.text = String(cfg.fakeIpFiltersText || "")
            }

            function saveNow() {
                const base = controller.proxySettings || ({})
                const out = {}
                const keys = Object.keys(base)
                for (let i = 0; i < keys.length; ++i) out[keys[i]] = base[keys[i]]
                const mp = parseInt(mixedPortField.text.trim(), 10)
                const ap = parseInt(apiPortField.text.trim(), 10)
                out.mixedPort = isNaN(mp) ? 7890 : mp
                out.apiPort = isNaN(ap) ? 19090 : ap
                out.tunStack = tunStackVal
                out.allowLan = allowLanVal
                out.l3TunEnabled = l3TunVal
                out.l3SystemProxy = l3SysProxyVal
                out.flushDnsOnSwitch = flushDnsVal
                out.easytierCoexist = easytierCoexistVal
                out.excludeCidrsText = excludeCidrsArea.text
                out.bypassProcessesText = bypassProcArea.text
                out.fakeIpFiltersText = fakeIpArea.text
                out.customOverrideYaml = customYamlVal
                controller.saveProxySettings(out)
            }

            Component.onCompleted: syncFromController()

            Connections {
                target: controller
                function onProxySettingsChanged() {
                    if (!mixedPortField.activeFocus && !apiPortField.activeFocus
                        && !excludeCidrsArea.fieldActiveFocus && !bypassProcArea.fieldActiveFocus
                        && !fakeIpArea.fieldActiveFocus && !overrideYamlPopup.visible) {
                        networkRoot.syncFromController()
                    }
                }
            }

            ScrollView {
                id: networkScroll
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                ScrollBar.vertical.policy: ScrollBar.AsNeeded

                Item {
                    width: networkScroll.availableWidth
                    implicitHeight: networkCol.implicitHeight + 16

                    ColumnLayout {
                        id: networkCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 22
                        anchors.rightMargin: 22
                        anchors.topMargin: 2
                        spacing: 12

                        // Dual Independent Subprocess Health Cards
                        GridLayout {
                            Layout.fillWidth: true
                            columns: toolsRoot.width >= 680 ? 2 : 1
                            columnSpacing: 12
                            rowSpacing: 10

                            UiControls.NetCard {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.minimumWidth: 0
                                elevated: true
                                customRadius: 20
                                implicitHeight: proxyProcCol.implicitHeight + 26

                                ColumnLayout {
                                    id: proxyProcCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 13
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        NetIcon { name: "proxies"; size: 18; color: theme.accent }

                                        Text {
                                            Layout.fillWidth: true
                                            text: "mihomo.exe"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSection
                                            font.weight: Font.Bold
                                        }

                                        UiControls.NetBadge {
                                            text: controller.proxyProcessRunning ? "运行中" : "已退出 (0 MB)"
                                            tone: controller.proxyProcessRunning ? "accent" : "neutral"
                                            showDot: true
                                            compact: true
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: "专用内存 " + toolsRoot.formatMb(controller.proxyMemoryMb)
                                            + (controller.proxyProcessPid > 0 ? ("  ·  PID " + controller.proxyProcessPid) : "")
                                            + "  ·  " + (controller.proxyCoreVersion || "Mihomo")
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeCaption
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        UiControls.NetButton {
                                            compact: true
                                            tonalStyle: true
                                            iconName: "refresh"
                                            text: "单独重启"
                                            enabled: !controller.busy
                                            onClicked: controller.restartProxyCore()
                                        }

                                        UiControls.NetButton {
                                            compact: true
                                            dangerStyle: true
                                            iconName: "pause"
                                            text: "停止进程"
                                            enabled: !controller.busy && controller.proxyProcessRunning
                                            onClicked: controller.stopProxyCore()
                                        }
                                    }
                                }
                            }

                            UiControls.NetCard {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.minimumWidth: 0
                                elevated: true
                                customRadius: 20
                                implicitHeight: meshProcCol.implicitHeight + 26

                                ColumnLayout {
                                    id: meshProcCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 13
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        NetIcon { name: "peers"; size: 18; color: theme.meshAccent }

                                        Text {
                                            Layout.fillWidth: true
                                            text: "EasyTierWorker.exe"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSection
                                            font.weight: Font.Bold
                                        }

                                        UiControls.NetBadge {
                                            text: controller.meshWorkerRunning ? "运行中" : "已退出 (0 MB)"
                                            tone: controller.meshWorkerRunning ? "mesh" : "neutral"
                                            showDot: true
                                            compact: true
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: "专用内存 " + toolsRoot.formatMb(controller.meshMemoryMb)
                                            + (controller.meshWorkerPid > 0 ? ("  ·  PID " + controller.meshWorkerPid) : "")
                                            + "  ·  UI 壳 " + toolsRoot.formatMb(controller.uiMemoryMb)
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeCaption
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        UiControls.NetButton {
                                            compact: true
                                            meshStyle: true
                                            iconName: "refresh"
                                            text: "单独重启"
                                            enabled: !controller.busy
                                            onClicked: controller.restartMeshWorker()
                                        }

                                        UiControls.NetButton {
                                            compact: true
                                            dangerStyle: true
                                            iconName: "pause"
                                            text: "停止 Worker"
                                            enabled: !controller.busy && controller.meshWorkerRunning
                                            onClicked: controller.stopMeshWorker()
                                        }
                                    }
                                }
                            }
                        }

                        // Live Dynamic Mesh Route-Exclude Card
                        UiControls.NetCard {
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: dynRouteCol.implicitHeight + 24

                            ColumnLayout {
                                id: dynRouteCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    NetIcon { name: "layers"; size: 17; color: theme.meshAccent }

                                    Text {
                                        Layout.fillWidth: true
                                        text: "实时防冲突排除网段（动态注入 Mihomo route-exclude-address）"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                        font.weight: Font.Bold
                                        elide: Text.ElideRight
                                    }

                                    UiControls.NetBadge {
                                        text: controller.autoSyncMeshRoutes ? (controller.dynamicMeshCidrs.length + " 条") : "已关闭"
                                        tone: controller.autoSyncMeshRoutes ? "mesh" : "neutral"
                                        compact: true
                                    }
                                }

                                Text {
                                    visible: controller.dynamicMeshCidrs.length === 0
                                    text: "当前暂无活跃 EasyTier 虚拟网段或宣告子网，启动组网后将自动同步"
                                    color: theme.faint
                                    font.pixelSize: theme.fontSizeCaption
                                }

                                Flow {
                                    visible: controller.dynamicMeshCidrs.length > 0
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Repeater {
                                        model: controller.dynamicMeshCidrs
                                        delegate: UiControls.NetBadge {
                                            required property var modelData
                                            text: String(modelData) + " ✓"
                                            tone: "mesh"
                                            compact: true
                                        }
                                    }
                                }
                            }
                        }

                        // Mihomo Core Settings Card
                        UiControls.NetCard {
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: netRowsCol.implicitHeight

                            ColumnLayout {
                                id: netRowsCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: 0

                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 44
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        Text { Layout.fillWidth: true; text: "混合代理端口 (mixed-port)"; color: theme.text; font.pixelSize: theme.fontSizeBody }
                                        UiControls.NetTextField {
                                            id: mixedPortField
                                            Layout.preferredWidth: 100
                                            placeholderText: "7890"
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 44
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        Text { Layout.fillWidth: true; text: "控制 API 端口"; color: theme.text; font.pixelSize: theme.fontSizeBody }
                                        UiControls.NetTextField {
                                            id: apiPortField
                                            Layout.preferredWidth: 100
                                            placeholderText: "19090"
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 46
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        Text { Layout.fillWidth: true; text: "TUN 协议栈"; color: theme.text; font.pixelSize: theme.fontSizeBody }
                                        UiControls.NetSegmentedBar {
                                            compact: true
                                            surfacePill: true
                                            currentValue: networkRoot.tunStackVal
                                            options: [
                                                { value: "mixed", label: "mixed" },
                                                { value: "gvisor", label: "gvisor" },
                                                { value: "system", label: "system" }
                                            ]
                                            onActivated: (val) => { networkRoot.tunStackVal = String(val) }
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 44
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 16
                                        Text { Layout.fillWidth: true; text: "允许局域网连接 (allow-lan)"; color: theme.text; font.pixelSize: theme.fontSizeBody }
                                        UiControls.NetSwitch {
                                            id: allowLanSw
                                            onToggled: networkRoot.allowLanVal = checked
                                            Binding { target: allowLanSw; property: "checked"; value: networkRoot.allowLanVal }
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                // Narrow-safe 2-row L3 options (zero text crowding at 880px)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 16
                                    Layout.rightMargin: 16
                                    Layout.topMargin: 8
                                    Layout.bottomMargin: 8
                                    spacing: 6

                                    Text {
                                        text: "L3 外网默认接管与切换清理"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                    }

                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 18

                                        UiControls.NetSwitch {
                                            id: l3TunSw
                                            text: "默认启用 TUN"
                                            onToggled: networkRoot.l3TunVal = checked
                                            Binding { target: l3TunSw; property: "checked"; value: networkRoot.l3TunVal }
                                        }
                                        UiControls.NetSwitch {
                                            id: l3SysSw
                                            text: "同步系统代理"
                                            onToggled: networkRoot.l3SysProxyVal = checked
                                            Binding { target: l3SysSw; property: "checked"; value: networkRoot.l3SysProxyVal }
                                        }
                                        UiControls.NetSwitch {
                                            id: flushDnsSw
                                            text: "切换时清理 DNS"
                                            onToggled: networkRoot.flushDnsVal = checked
                                            Binding { target: flushDnsSw; property: "checked"; value: networkRoot.flushDnsVal }
                                        }
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16; Layout.preferredHeight: 1; color: theme.hairline }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.margins: 12
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "额外静态排除网段 (CIDR)"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextArea {
                                                id: excludeCidrsArea
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 86
                                                placeholderText: "10.66.66.0/24"
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "直连放行进程"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextArea {
                                                id: bypassProcArea
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 86
                                                placeholderText: "EasyTierWorker.exe"
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "Fake-IP 过滤"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextArea {
                                                id: fakeIpArea
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 86
                                                placeholderText: "*.lan"
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Custom Override YAML Entry Card
                        UiControls.NetCard {
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: 48

                            ToolMenuRow {
                                anchors.fill: parent
                                iconName: "edit"
                                iconColor: theme.accent
                                titleText: "自定义覆写 YAML"
                                summaryText: networkRoot.customYamlVal.trim().length > 0 ? "已配置" : "未配置"
                                onClicked: {
                                    overrideYamlArea.text = networkRoot.customYamlVal
                                    overrideYamlPopup.open()
                                }
                            }
                        }
                    }
                }
            }

            // Custom Override YAML Modal Editor (with Overlay.modal dim + Overlay center)
            Popup {
                id: overrideYamlPopup
                anchors.centerIn: Overlay.overlay
                width: Math.max(360, Math.min((Overlay.overlay ? Overlay.overlay.width : 980) - 48, 720))
                height: Math.max(260, Math.min((Overlay.overlay ? Overlay.overlay.height : 680) - 44, 480))
                modal: true
                focus: true
                padding: 18
                closePolicy: Popup.CloseOnEscape

                onOpened: controller.setDialogOpen(true)
                onClosed: controller.setDialogOpen(false)

                Overlay.modal: Rectangle {
                    color: theme.withAlpha("#000000", theme.dark ? 0.54 : 0.28)
                }

                background: UiControls.NetCard {
                    elevated: true
                    customRadius: 20
                }

                contentItem: ColumnLayout {
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            Layout.fillWidth: true
                            text: "自定义覆写 YAML"
                            color: theme.text
                            font.pixelSize: theme.fontSizeSection
                            font.weight: Font.Bold
                        }
                        UiControls.NetCloseButton {
                            onClicked: overrideYamlPopup.close()
                        }
                    }

                    UiControls.NetTextArea {
                        id: overrideYamlArea
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        monoFont: true
                        placeholderText: "# 追加合并到运行时配置的 YAML 片段"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        UiControls.NetButton {
                            subtleStyle: true
                            text: "清空"
                            onClicked: overrideYamlArea.text = ""
                        }

                        Item { Layout.fillWidth: true }

                        UiControls.NetButton {
                            subtleStyle: true
                            text: "取消"
                            onClicked: overrideYamlPopup.close()
                        }

                        UiControls.NetButton {
                            primaryStyle: true
                            text: "保存"
                            enabled: !controller.busy
                            onClicked: {
                                networkRoot.customYamlVal = overrideYamlArea.text
                                networkRoot.saveNow()
                                overrideYamlPopup.close()
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Subpage Component 3: Remote Config Server & VPN Portal ("remote")
    // =========================================================================
    Component {
        id: remoteSubpageComp

        ScrollView {
            id: remoteScroll
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

            property bool remoteSecureMode: true
            property string remoteErrorText: ""

            function syncFromController() {
                const cfg = controller.remoteConfig || ({})
                serverUrlField.text = cfg.serverUrl ? String(cfg.serverUrl) : ""
                remoteHostField.text = cfg.hostname ? String(cfg.hostname) : ""
                machineIdField.text = cfg.machineId ? String(cfg.machineId) : ""
                remoteSecureMode = cfg.secureMode !== undefined ? Boolean(cfg.secureMode) : true
                remoteErrorText = ""
            }

            function connectRemote() {
                const url = serverUrlField.text.trim()
                if (url.length === 0) {
                    remoteErrorText = "请输入配置服务器地址（如 udp://config-server.easytier.cn:22020/username）"
                    serverUrlField.forceActiveFocus()
                    return
                }
                remoteErrorText = ""
                controller.saveAndStartRemoteServer({
                    enabled: true,
                    serverUrl: url,
                    hostname: remoteHostField.text.trim(),
                    machineId: machineIdField.text.trim(),
                    secureMode: remoteSecureMode
                })
            }

            Component.onCompleted: syncFromController()

            Connections {
                target: controller
                function onRemoteStateChanged() {
                    if (!serverUrlField.activeFocus && !remoteHostField.activeFocus) {
                        remoteScroll.syncFromController()
                    }
                }
            }

            Item {
                width: remoteScroll.availableWidth
                implicitHeight: remoteCol.implicitHeight + 24

                ColumnLayout {
                    id: remoteCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 22
                    anchors.rightMargin: 22
                    anchors.topMargin: 4
                    spacing: 14

                    // 3-State Remote Hosting Status Card (fixes false "未连接" in LAN standby!)
                    UiControls.NetCard {
                        Layout.fillWidth: true
                        elevated: true
                        customRadius: 20
                        implicitHeight: remoteTopRow.implicitHeight + 32

                        RowLayout {
                            id: remoteTopRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 12

                            NetIcon {
                                name: "server"
                                size: 20
                                color: (controller.remoteConnected || toolsRoot.remoteStandbyConfigured)
                                    ? theme.meshAccent
                                    : theme.subtext
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "云端 Config Server 托管"
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeSection
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: controller.remoteConnected
                                        ? "已连接远程配置服务器，组网实例由云端同步托管"
                                        : (toolsRoot.remoteStandbyConfigured
                                            ? "已配置远程配置服务器，离开信任内网后自动连接"
                                            : "未连接，填写服务器地址后点击保存并连接")
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    elide: Text.ElideRight
                                }
                            }

                            UiControls.NetBadge {
                                text: controller.remoteConnected
                                    ? "已连接"
                                    : (toolsRoot.remoteStandbyConfigured ? "已配置 · 内网待机" : "未连接")
                                tone: controller.remoteConnected
                                    ? "mesh"
                                    : (toolsRoot.remoteStandbyConfigured ? "warning" : "neutral")
                                showDot: true
                                compact: true
                            }

                            UiControls.NetButton {
                                visible: controller.remoteMode
                                tonalStyle: true
                                compact: true
                                text: "返回本地组网"
                                onClicked: controller.setRemoteMode(false)
                            }
                        }
                    }

                    Rectangle {
                        visible: remoteScroll.remoteErrorText.length > 0
                        Layout.fillWidth: true
                        implicitHeight: remoteErrTxt.implicitHeight + 18
                        radius: theme.rounded ? 12 : 0
                        color: theme.withAlpha(theme.danger, theme.dark ? 0.22 : 0.12)

                        Text {
                            id: remoteErrTxt
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            text: remoteScroll.remoteErrorText
                            color: theme.danger
                            font.pixelSize: theme.fontSizeSmall
                            wrapMode: Text.WordWrap
                        }
                    }

                    UiControls.NetCard {
                        Layout.fillWidth: true
                        elevated: true
                        customRadius: 20
                        implicitHeight: remoteFormCol.implicitHeight + 32

                        ColumnLayout {
                            id: remoteFormCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: "配置服务器地址"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                    }
                                    UiControls.NetButton {
                                        compact: true
                                        tonalStyle: true
                                        pill: true
                                        iconName: "link"
                                        text: "填入官方模板"
                                        onClicked: {
                                            serverUrlField.text = "udp://config-server.easytier.cn:22020/"
                                            serverUrlField.forceActiveFocus()
                                        }
                                    }
                                }

                                UiControls.NetTextField {
                                    id: serverUrlField
                                    Layout.fillWidth: true
                                    placeholderText: "udp://config-server.easytier.cn:22020/username"
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    spacing: 6
                                    Text { text: "本机主机名"; color: theme.subtext; font.pixelSize: theme.fontSizeSmall; font.weight: Font.Bold }
                                    UiControls.NetTextField {
                                        id: remoteHostField
                                        Layout.fillWidth: true
                                        placeholderText: "留空自动使用系统主机名"
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    spacing: 6
                                    Text { text: "机器码 (Machine ID)"; color: theme.subtext; font.pixelSize: theme.fontSizeSmall; font.weight: Font.Bold }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        UiControls.NetTextField {
                                            id: machineIdField
                                            Layout.fillWidth: true
                                            readOnly: true
                                            placeholderText: "自动生成"
                                        }
                                        UiControls.NetIconButton {
                                            iconName: "copy"
                                            tonal: true
                                            tooltip: "复制机器码"
                                            enabled: machineIdField.text.length > 0
                                            onClicked: controller.copyText(machineIdField.text)
                                        }
                                    }
                                }
                            }

                            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Text {
                                    Layout.fillWidth: true
                                    text: "启用安全模式 (Secure Mode)"
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeBody
                                }
                                UiControls.NetSwitch {
                                    id: remoteSecureSw
                                    activeColor: theme.meshAccent
                                    onToggled: remoteScroll.remoteSecureMode = checked
                                    Binding { target: remoteSecureSw; property: "checked"; value: remoteScroll.remoteSecureMode }
                                }
                            }
                        }
                    }

                    UiControls.NetCard {
                        Layout.fillWidth: true
                        elevated: true
                        customRadius: 20
                        implicitHeight: 54

                        ToolMenuRow {
                            anchors.fill: parent
                            iconName: "vpn"
                            iconColor: theme.meshAccent
                            titleText: "打开 WireGuard VPN Portal 客户端配置"
                            summaryText: controller.selectedInstanceId.length > 0 ? "查看并复制" : "未选择组网实例"
                            clickable: controller.selectedInstanceId.length > 0
                            onClicked: toolsRoot.openVpnPortalEntry()
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Subpage Component 4: Legacy Plugins One-Click Migration ("migration")
    // =========================================================================
    Component {
        id: migrationSubpageComp

        ScrollView {
            id: migrationScroll
            contentWidth: availableWidth
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

            property bool overwriteMigrationVal: false

            Item {
                width: migrationScroll.availableWidth
                implicitHeight: migCol.implicitHeight + 28

                ColumnLayout {
                    id: migCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 22
                    anchors.rightMargin: 22
                    anchors.topMargin: 4
                    spacing: 16

                    UiControls.NetCard {
                        visible: Boolean(toolsRoot.legacyInfo.anyProcessRunning)
                        Layout.fillWidth: true
                        blockTone: true
                        customRadius: 16
                        implicitHeight: procWarnRow.implicitHeight + 24

                        RowLayout {
                            id: procWarnRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 12

                            NetIcon { name: "warning"; size: 20; color: theme.delayWarn }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: "检测到旧版独立插件进程正在运行"
                                    color: theme.delayWarn
                                    font.pixelSize: theme.fontSizeBody
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: (toolsRoot.legacyInfo.legacyMihomoProcessRunning ? "MihomoPlugin.exe " : "")
                                        + (toolsRoot.legacyInfo.legacyEasyTierProcessRunning ? "EasyTierPlugin.exe " : "")
                                        + "同时运行可能导致 7890 端口或 TUN 网卡冲突，建议先在 Win顺 插件管理中停用旧版插件。"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: toolsRoot.width >= 680 ? 2 : 1
                        columnSpacing: 12
                        rowSpacing: 12

                        UiControls.NetCard {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.minimumWidth: 0
                            elevated: true
                            customRadius: 20
                            implicitHeight: legMhCol.implicitHeight + 32

                            ColumnLayout {
                                id: legMhCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 16
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    NetIcon { name: "proxies"; size: 18; color: theme.accent }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "旧版 Mihomo 代理插件"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSection
                                        font.weight: Font.Bold
                                    }
                                    UiControls.NetBadge {
                                        text: toolsRoot.legacyInfo.mihomoDataFound ? "已检测到" : "未发现"
                                        tone: toolsRoot.legacyInfo.mihomoDataFound ? "accent" : "neutral"
                                        compact: true
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: toolsRoot.legacyInfo.mihomoDataFound
                                        ? ("订阅配置 " + Number(toolsRoot.legacyInfo.mihomoProfileCount || 0)
                                            + " 个 · 旁路由锚点 " + Number(toolsRoot.legacyInfo.mihomoAnchorCount || 0) + " 个（含 Secret）")
                                        : "未在同级目录找到 libo0118.mihomo.data"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    wrapMode: Text.WordWrap
                                }

                                Text {
                                    visible: String(toolsRoot.legacyInfo.mihomoDataDir || "").length > 0
                                    Layout.fillWidth: true
                                    text: String(toolsRoot.legacyInfo.mihomoDataDir || "")
                                    color: theme.faint
                                    font.pixelSize: theme.fontSizeCaption
                                    elide: Text.ElideMiddle
                                }
                            }
                        }

                        UiControls.NetCard {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.minimumWidth: 0
                            elevated: true
                            customRadius: 20
                            implicitHeight: legEtCol.implicitHeight + 32

                            ColumnLayout {
                                id: legEtCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 16
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    NetIcon { name: "peers"; size: 18; color: theme.meshAccent }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "旧版 EasyTier 组网插件"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSection
                                        font.weight: Font.Bold
                                    }
                                    UiControls.NetBadge {
                                        text: toolsRoot.legacyInfo.easytierDataFound ? "已检测到" : "未发现"
                                        tone: toolsRoot.legacyInfo.easytierDataFound ? "mesh" : "neutral"
                                        compact: true
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: toolsRoot.legacyInfo.easytierDataFound
                                        ? ("组网实例 " + Number(toolsRoot.legacyInfo.easytierNetworkCount || 0) + " 个"
                                            + (toolsRoot.legacyInfo.hasRemoteConfig ? " · 含远程配置" : "")
                                            + (toolsRoot.legacyInfo.hasAutoBypassConfig ? " · 含内网避让" : ""))
                                        : "未在同级目录找到 libo0118.easytier.data"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    wrapMode: Text.WordWrap
                                }

                                Text {
                                    visible: String(toolsRoot.legacyInfo.easytierDataDir || "").length > 0
                                    Layout.fillWidth: true
                                    text: String(toolsRoot.legacyInfo.easytierDataDir || "")
                                    color: theme.faint
                                    font.pixelSize: theme.fontSizeCaption
                                    elide: Text.ElideMiddle
                                }
                            }
                        }
                    }

                    UiControls.NetCard {
                        Layout.fillWidth: true
                        elevated: true
                        customRadius: 20
                        implicitHeight: migActionCol.implicitHeight + 32

                        ColumnLayout {
                            id: migActionCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 16
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: "一键无损合并导入"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSection
                                        font.weight: Font.Bold
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: Boolean(toolsRoot.legacyInfo.anyLegacyFound)
                                            ? String(toolsRoot.legacyInfo.summary || "仅读取复制旧版配置目录，绝不删除或修改原目录文件。")
                                            : "未发现同级旧版独立插件目录，无需迁移。"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeSmall
                                        wrapMode: Text.WordWrap
                                    }
                                }

                                UiControls.NetBadge {
                                    visible: Boolean(toolsRoot.legacyInfo.alreadyMigrated)
                                    text: "已完成过导入"
                                    tone: "success"
                                    compact: true
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                UiControls.NetSwitch {
                                    id: overwriteSw
                                    text: "覆盖同名现有配置"
                                    enabled: Boolean(toolsRoot.legacyInfo.anyLegacyFound)
                                    onToggled: migrationScroll.overwriteMigrationVal = checked
                                    Binding { target: overwriteSw; property: "checked"; value: migrationScroll.overwriteMigrationVal }
                                }

                                Item { Layout.fillWidth: true }

                                UiControls.NetButton {
                                    primaryStyle: true
                                    iconName: "import"
                                    text: "立即无损导入"
                                    enabled: !controller.busy && Boolean(toolsRoot.legacyInfo.anyLegacyFound)
                                    onClicked: controller.importLegacyPluginData(migrationScroll.overwriteMigrationVal)
                                }
                            }

                            Rectangle {
                                visible: Boolean(toolsRoot.lastMigrationReport)
                                Layout.fillWidth: true
                                implicitHeight: migRepTxt.implicitHeight + 18
                                radius: theme.rounded ? 12 : 0
                                color: toolsRoot.lastMigrationReport && toolsRoot.lastMigrationReport.ok
                                    ? theme.withAlpha(theme.delayGood, theme.dark ? 0.18 : 0.12)
                                    : theme.withAlpha(theme.delayBad, theme.dark ? 0.20 : 0.12)

                                Text {
                                    id: migRepTxt
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 14
                                    text: toolsRoot.lastMigrationReport
                                        ? String(toolsRoot.lastMigrationReport.summary || "导入完成")
                                        : ""
                                    color: toolsRoot.lastMigrationReport && toolsRoot.lastMigrationReport.ok
                                        ? theme.delayGood
                                        : theme.delayBad
                                    font.pixelSize: theme.fontSizeSmall
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Subpage Component 5: Unified Logs & Mesh Events ("logs")
    // =========================================================================
    Component {
        id: logsSubpageComp

        Item {
            id: logsRoot

            property string logLevelFilter: "all"
            property string expandedEventKey: ""
            property bool followLogTail: true

            function levelColor(level) {
                const l = String(level || "").toLowerCase()
                if (l === "error") return theme.delayBad
                if (l === "warn" || l === "warning") return theme.delayWarn
                if (l === "debug") return theme.faint
                return theme.accent
            }

            function eventSeverityColor(sev) {
                const s = String(sev || "").toLowerCase()
                if (s === "error" || s === "danger") return theme.delayBad
                if (s === "warn" || s === "warning") return theme.delayWarn
                if (s === "success" || s === "ok") return theme.delayGood
                return theme.meshAccent
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.bottomMargin: 18
                spacing: 10

                // Level Filter Bar (only for Proxy Logs tab)
                RowLayout {
                    visible: toolsRoot.logsTabIndex === 0
                    Layout.fillWidth: true
                    spacing: 10

                    UiControls.NetSegmentedBar {
                        compact: true
                        surfacePill: true
                        currentValue: logsRoot.logLevelFilter
                        options: [
                            { value: "all", label: "全部" },
                            { value: "info", label: "INFO" },
                            { value: "warn", label: "WARN" },
                            { value: "error", label: "ERROR" }
                        ]
                        onActivated: (val) => { logsRoot.logLevelFilter = String(val) }
                    }

                    Item { Layout.fillWidth: true }

                    UiControls.NetBadge {
                        text: controller.logModel.count + " 条记录"
                        tone: "neutral"
                        compact: true
                    }
                }

                // Tab 0: Proxy & Unified Runtime Logs (spacing: 0 -> zero gaps for hidden items!)
                UiControls.NetCard {
                    visible: toolsRoot.logsTabIndex === 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    elevated: true
                    customRadius: 20

                    Item {
                        anchors.fill: parent
                        anchors.margins: 12

                        ColumnLayout {
                            visible: controller.logModel.count === 0
                            anchors.centerIn: parent
                            spacing: 8
                            NetIcon { Layout.alignment: Qt.AlignHCenter; name: "log"; size: 28; color: theme.faint }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: "暂无运行日志"
                                color: theme.text
                                font.pixelSize: theme.fontSizeBody
                                font.weight: Font.Bold
                            }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: "当场景切换、代理启停或订阅更新发生时，实时日志将显示在此处"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                            }
                        }

                        ListView {
                            id: logListView
                            visible: controller.logModel.count > 0
                            anchors.fill: parent
                            clip: true
                            reuseItems: true
                            model: controller.logModel
                            spacing: 0
                            onAtYEndChanged: logsRoot.followLogTail = atYEnd
                            onCountChanged: {
                                if (count > 0 && logsRoot.followLogTail) {
                                    positionViewAtEnd()
                                }
                            }
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                            delegate: Item {
                                id: logDel
                                required property int index
                                required property string time
                                required property string level
                                required property string source
                                required property string message

                                readonly property string lvl: String(level || "info").toLowerCase()
                                readonly property bool passFilter: logsRoot.logLevelFilter === "all"
                                    || lvl === logsRoot.logLevelFilter
                                    || (logsRoot.logLevelFilter === "warn" && lvl === "warning")

                                visible: passFilter
                                width: ListView.view ? Math.max(0, ListView.view.width - 8) : 0
                                height: passFilter ? (logRow.implicitHeight + 12) : 0

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 2
                                    radius: 8
                                    color: logDel.index % 2 === 0 ? theme.cardSurface : "transparent"

                                    RowLayout {
                                        id: logRow
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            text: logDel.time
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                        }

                                        Text {
                                            Layout.preferredWidth: 44
                                            text: String(logDel.level || "INFO").toUpperCase()
                                            color: logsRoot.levelColor(logDel.level)
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: Font.Bold
                                        }

                                        Text {
                                            text: "[" + (logDel.source || "net") + "]"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: logDel.message
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSmall
                                            wrapMode: Text.WrapAnywhere
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Tab 1: Mesh Runtime Events Timeline (Virtualized ListView)
                Item {
                    visible: toolsRoot.logsTabIndex === 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    UiControls.NetCard {
                        visible: controller.eventModel.count === 0
                        anchors.fill: parent
                        elevated: true
                        customRadius: 20

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 10
                            NetIcon { Layout.alignment: Qt.AlignHCenter; name: "log"; size: 28; color: theme.faint }
                            Text { Layout.alignment: Qt.AlignHCenter; text: "暂无组网运行事件"; color: theme.subtext; font.pixelSize: theme.fontSizeBody }
                        }
                    }

                    ListView {
                        id: eventListView
                        visible: controller.eventModel.count > 0
                        anchors.fill: parent
                        clip: true
                        reuseItems: true
                        spacing: 8
                        model: controller.eventModel
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                        delegate: UiControls.NetCard {
                            id: evCard
                            required property int index
                            required property string timeText
                            required property string rawTime
                            required property string eventType
                            required property string title
                            required property string summary
                            required property string rawJson
                            required property string severity

                            readonly property string evKey: rawTime + "|" + eventType + "|" + String(index)
                            readonly property bool expanded: logsRoot.expandedEventKey === evKey

                            width: ListView.view ? Math.max(0, ListView.view.width - 8) : 300
                            elevated: false
                            customRadius: 16
                            implicitHeight: evCol.implicitHeight + 24

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    logsRoot.expandedEventKey = evCard.expanded ? "" : evCard.evKey
                                }
                            }

                            ColumnLayout {
                                id: evCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Rectangle {
                                        Layout.preferredWidth: 8
                                        Layout.preferredHeight: 8
                                        radius: 4
                                        color: logsRoot.eventSeverityColor(evCard.severity)
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: evCard.title.length > 0 ? evCard.title : evCard.eventType
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                        font.weight: Font.Bold
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        text: evCard.timeText
                                        color: theme.faint
                                        font.pixelSize: theme.fontSizeCaption
                                    }

                                    NetIcon {
                                        name: evCard.expanded ? "chevron_down" : "chevron_right"
                                        size: 14
                                        color: theme.faint
                                    }
                                }

                                Text {
                                    visible: evCard.summary.length > 0
                                    Layout.fillWidth: true
                                    text: evCard.summary
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    wrapMode: Text.WordWrap
                                }

                                Rectangle {
                                    visible: evCard.expanded && evCard.rawJson.length > 0
                                    Layout.fillWidth: true
                                    implicitHeight: jsonCol.implicitHeight + 16
                                    color: theme.cardSurface
                                    radius: theme.rounded ? 10 : 0

                                    ColumnLayout {
                                        id: jsonCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 8
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                Layout.fillWidth: true
                                                text: evCard.eventType
                                                color: theme.subtext
                                                font.pixelSize: theme.fontSizeCaption
                                                elide: Text.ElideRight
                                            }
                                            UiControls.NetButton {
                                                compact: true
                                                subtleStyle: true
                                                text: "复制 JSON"
                                                onClicked: controller.copyText(evCard.rawJson)
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: evCard.rawJson
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeCaption
                                            font.family: "Consolas"
                                            wrapMode: Text.WrapAnywhere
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
}
