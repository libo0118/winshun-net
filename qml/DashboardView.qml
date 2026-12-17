import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes

Item {
    id: dashRoot

    property int bottomListTab: 0 // 0 = 实时连接, 1 = 组网节点

    readonly property string cookie12Svg: "M 97.50 50.00 C 97.50 51.89 94.69 53.97 93.13 55.68 C 91.57 57.38 88.64 58.40 88.15 60.22 C 87.66 62.05 89.69 64.39 90.19 66.65 C 90.69 68.90 92.08 72.11 91.14 73.75 C 90.19 75.39 86.71 75.78 84.51 76.48 C 82.31 77.18 79.27 76.59 77.93 77.93 C 76.59 79.27 77.18 82.31 76.48 84.51 C 75.78 86.71 75.39 90.19 73.75 91.14 C 72.11 92.08 68.90 90.69 66.65 90.19 C 64.39 89.69 62.05 87.66 60.22 88.15 C 58.40 88.64 57.38 91.57 55.68 93.13 C 53.97 94.69 51.89 97.50 50.00 97.50 C 48.11 97.50 46.03 94.69 44.32 93.13 C 42.62 91.57 41.60 88.64 39.78 88.15 C 37.95 87.66 35.61 89.69 33.35 90.19 C 31.10 90.69 27.89 92.08 26.25 91.14 C 24.61 90.19 24.22 86.71 23.52 84.51 C 22.82 82.31 23.41 79.27 22.07 77.93 C 20.73 76.59 17.69 77.18 15.49 76.48 C 13.29 75.78 9.81 75.39 8.86 73.75 C 7.92 72.11 9.31 68.90 9.81 66.65 C 10.31 64.39 12.34 62.05 11.85 60.22 C 11.36 58.40 8.43 57.38 6.87 55.68 C 5.31 53.97 2.50 51.89 2.50 50.00 C 2.50 48.11 5.31 46.03 6.87 44.32 C 8.43 42.62 11.36 41.60 11.85 39.78 C 12.34 37.95 10.31 35.61 9.81 33.35 C 9.31 31.10 7.92 27.89 8.86 26.25 C 9.81 24.61 13.29 24.22 15.49 23.52 C 17.69 22.82 20.73 23.41 22.07 22.07 C 23.41 20.73 22.82 17.69 23.52 15.49 C 24.22 13.29 24.61 9.81 26.25 8.86 C 27.89 7.92 31.10 9.31 33.35 9.81 C 35.61 10.31 37.95 12.34 39.78 11.85 C 41.60 11.36 42.62 8.43 44.32 6.87 C 46.03 5.31 48.11 2.50 50.00 2.50 C 51.89 2.50 53.97 5.31 55.68 6.87 C 57.38 8.43 58.40 11.36 60.22 11.85 C 62.05 12.34 64.39 10.31 66.65 9.81 C 68.90 9.31 72.11 7.92 73.75 8.86 C 75.39 9.81 75.78 13.29 76.48 15.49 C 77.18 17.69 76.59 20.73 77.93 22.07 C 79.27 23.41 82.31 22.82 84.51 23.52 C 86.71 24.22 90.19 24.61 91.14 26.25 C 92.08 27.89 90.69 31.10 90.19 33.35 C 89.69 35.61 87.66 37.95 88.15 39.78 C 88.64 41.60 91.57 42.62 93.13 44.32 C 94.69 46.03 97.50 48.11 97.50 50.00 Z"

    readonly property var meshRt: controller.selectedRuntime || ({})
    readonly property var meshProf: controller.selectedProfile || ({})
    readonly property var proxyCfg: controller.proxySettings || ({})
    readonly property int mixedPortNum: Number(proxyCfg.mixedPort) > 0 ? Number(proxyCfg.mixedPort) : 7890
    readonly property string meshVirtualIp: String(meshRt.virtualIpv4 || meshProf.ipv4 || "").trim()
    readonly property string meshNatType: String(meshRt.natType || "").trim()
    readonly property string meshInstName: String(meshProf.instanceName || meshRt.instanceName || "").trim()
    readonly property bool meshActive: controller.meshRunningCount > 0 && !controller.meshStandby
    readonly property int meshPeerTotal: {
        const _rt = controller.selectedRuntime
        return controller.peerModel ? controller.peerModel.totalCount : 0
    }
    readonly property var meshCidrsList: Array.isArray(controller.dynamicMeshCidrs) ? controller.dynamicMeshCidrs : []

    readonly property real memTotalSafe: Math.max(1.0, Number(controller.totalMemoryMb) || 0.0)
    readonly property real memUiRatio: Math.max(0.0, Math.min(1.0, (Number(controller.uiMemoryMb) || 0.0) / memTotalSafe))
    readonly property real memProxyRatio: Math.max(0.0, Math.min(1.0 - memUiRatio, (Number(controller.proxyMemoryMb) || 0.0) / memTotalSafe))
    readonly property real memMeshRatio: Math.max(0.0, Math.min(1.0 - memUiRatio - memProxyRatio, (Number(controller.meshMemoryMb) || 0.0) / memTotalSafe))

    readonly property int gap: 12
    readonly property int padH: 22
    readonly property int gridW: Math.max(600, Math.floor(dashRoot.width - padH * 2))
    readonly property int halfW: Math.floor((gridW - gap) / 2)
    readonly property int halfRightW: gridW - gap - halfW
    readonly property int colW: Math.floor((gridW - gap * 3) / 4)
    readonly property int colLastW: gridW - gap * 3 - colW * 3
    readonly property int r2LeftW: Math.floor((gridW - gap) * 0.574)
    readonly property int r2RightW: gridW - gap - r2LeftW
    readonly property int r4LeftW: Math.floor((gridW - gap) * 0.60)
    readonly property int r4RightW: gridW - gap - r4LeftW

    function handleEscape() {
        if (scenePopup.visible) {
            scenePopup.close()
        }
    }

    function sceneDotColor() {
        if (controller.sceneProbing) return theme.delayWarn
        if (String(controller.proxyApiError || "").length > 0 || controller.proxyControlUnauthorized) return theme.delayBad
        if (controller.sceneName === "no_network") return theme.delayWarn
        if (controller.proxyRunning || controller.proxyTier === "L1" || controller.meshRunningCount > 0) return theme.delayGood
        return theme.faint
    }

    function proxyDotColor() {
        if (String(controller.proxyApiError || "").length > 0 || controller.proxyControlUnauthorized) return theme.delayBad
        if (controller.proxyRunning || controller.proxyTier === "L1") return theme.delayGood
        return theme.faint
    }

    function meshDotColor() {
        if (controller.meshStandby) return theme.delayWarn
        if (controller.meshRunningCount > 0) return theme.meshAccent
        return theme.faint
    }

    function latencyText(ms) {
        if (ms > 0) return ms + " ms"
        if (ms === 0) return "超时"
        return "--"
    }

    function latencyColor(ms) {
        if (ms < 0) return theme.faint
        if (ms === 0 || ms >= 600) return theme.delayBad
        if (ms <= 260) return theme.delayGood
        return theme.delayWarn
    }

    function routeToneColor(routeType, isSelf) {
        if (isSelf) return theme.accent
        const rt = String(routeType || "").toLowerCase()
        if (rt.indexOf("p2p") >= 0 || rt.indexOf("直连") >= 0) return theme.meshAccent
        if (rt.indexOf("relay") >= 0 || rt.indexOf("中继") >= 0 || rt.indexOf("中转") >= 0) return theme.delayWarn
        return theme.subtext
    }

    function isDirectOrMeshChain(chains, host) {
        const ch = String(chains || "").toLowerCase()
        if (ch.indexOf("direct") >= 0 || ch.indexOf("easytier") >= 0 || ch.indexOf("直连") >= 0) return true
        const h = String(host || "")
        if (h.startsWith("10.126.") || h.startsWith("10.66.") || h.startsWith("10.144.") || h.startsWith("10.88.")) return true
        return false
    }

    function togglePrimaryMesh() {
        if (controller.meshRunningCount > 0) {
            if (controller.selectedInstanceId.length > 0 && Boolean(meshRt.running)) {
                controller.toggleNetwork(controller.selectedInstanceId, false)
            } else {
                controller.stopAllNetworks()
            }
        } else {
            if (controller.selectedInstanceId.length > 0) {
                controller.toggleNetwork(controller.selectedInstanceId, true)
            } else {
                controller.startAllNetworks()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // 58px Clean Header Bar: Title + Global Scene LiveStatus Pill + Refresh
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 58

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: dashRoot.padH
                anchors.rightMargin: dashRoot.padH
                spacing: 10

                Text {
                    text: "仪表盘"
                    color: theme.text
                    font.pixelSize: theme.fontSizeTitle
                    font.weight: Font.Bold
                }

                Item { Layout.fillWidth: true }

                // Global Scene LiveStatus Pill Button
                Rectangle {
                    id: scenePillBtn
                    implicitWidth: scenePillRow.implicitWidth + 20
                    implicitHeight: 34
                    radius: theme.rounded ? 17 : 0
                    color: scenePillMouse.containsMouse || scenePopup.visible
                        ? theme.insetSurface : theme.surface
                    Behavior on color { ColorAnimation { duration: 90 } }

                    Row {
                        id: scenePillRow
                        anchors.centerIn: parent
                        spacing: 7

                        Rectangle {
                            width: 7
                            height: 7
                            radius: 3.5
                            color: dashRoot.sceneDotColor()
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            text: controller.sceneLabel || "智能检测中"
                            color: theme.text
                            font.pixelSize: theme.fontSizeSmall
                            font.weight: Font.Bold
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        NetIcon {
                            name: "chevron_down"
                            size: 14
                            color: theme.subtext
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: scenePillMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (scenePopup.visible) scenePopup.close()
                            else scenePopup.open()
                        }
                    }
                }

                UiControls.NetIconButton {
                    iconName: "refresh"
                    iconColor: theme.subtext
                    tonal: true
                    tooltipText: "刷新状态 (F5)"
                    enabled: !controller.busy
                    onClicked: controller.refreshNow()
                }
            }
        }

        // =====================================================================
        // 4-Row Dual-Engine FlClash Bento Grid
        // =====================================================================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: dashRoot.padH
            Layout.rightMargin: dashRoot.padH
            Layout.bottomMargin: 18
            spacing: dashRoot.gap

            // -----------------------------------------------------------------
            // Row 1 (156px): Proxy Hero (Ocean Blue) + Mesh Hero (Emerald Teal)
            // -----------------------------------------------------------------
            Row {
                Layout.fillWidth: true
                height: 156
                spacing: dashRoot.gap

                // Left Hero: Proxy (Mihomo)
                UiControls.NetCard {
                    width: dashRoot.halfW
                    height: 156
                    elevated: true
                    customRadius: 24

                    Item {
                        anchors.fill: parent
                        clip: true

                        Shape {
                            width: 100
                            height: 100
                            x: parent.width - 148
                            y: -48
                            preferredRendererType: controller.hardwareAccelerated ? Shape.CurveRenderer : Shape.GeometryRenderer
                            transform: Scale { xScale: 2.15; yScale: 2.15 }

                            ShapePath {
                                strokeColor: "transparent"
                                strokeWidth: 0
                                fillColor: theme.tonalBlob
                                PathSvg { path: dashRoot.cookie12Svg }
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 18
                        anchors.topMargin: 15
                        anchors.bottomMargin: 15
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                NetIcon {
                                    name: "shield"
                                    size: 16
                                    color: theme.accent
                                }

                                Text {
                                    text: "代理"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    font.weight: Font.Bold
                                }

                                UiControls.NetBadge {
                                    labelText: controller.proxyTierLabel || "待机"
                                    dotColor: dashRoot.proxyDotColor()
                                    bgColor: theme.cardSurface
                                    textColor: theme.text
                                    boldText: true
                                    maxLabelWidth: 130
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: controller.activeProxyNode.length > 0
                                        ? controller.activeProxyNode
                                        : (controller.proxyTier === "L1" ? "旁路由接管" : (controller.proxyRunning ? "代理运行中" : "已暂停"))
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeHero
                                    font.weight: Font.Bold
                                    elide: Text.ElideRight
                                }

                                Text {
                                    visible: controller.activeProxyDelayMs > 0
                                    text: controller.activeProxyDelayMs + " ms"
                                    color: dashRoot.latencyColor(controller.activeProxyDelayMs)
                                    font.pixelSize: theme.fontSizeSmall
                                    font.weight: Font.Bold
                                    font.family: "Consolas"
                                }
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 18

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: "配置 · 端口"
                                        color: theme.faint
                                        font.pixelSize: theme.fontSizeCaption
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: (controller.activeProfileName || "未选配置") + " · :" + dashRoot.mixedPortNum
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                        elide: Text.ElideRight
                                    }
                                }

                                ColumnLayout {
                                    spacing: 2
                                    Text {
                                        text: "运行时长"
                                        color: theme.faint
                                        font.pixelSize: theme.fontSizeCaption
                                    }
                                    Text {
                                        text: controller.proxyUptimeText || "00:00:00"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                        font.family: "Consolas"
                                    }
                                }
                            }
                        }

                        UiControls.NetScallopedFab {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: 74
                            implicitHeight: 74
                            active: controller.proxyRunning
                            busy: controller.busy
                            accentColor: theme.accentFill
                            idleColor: theme.accentSoft
                            iconColor: theme.accentText
                            idleIconColor: theme.accent
                            onClicked: controller.toggleProxy()
                        }
                    }
                }

                // Right Hero: Mesh (EasyTier — Emerald Teal Accent)
                UiControls.NetCard {
                    width: dashRoot.halfRightW
                    height: 156
                    elevated: true
                    customRadius: 24

                    Item {
                        anchors.fill: parent
                        clip: true

                        Shape {
                            width: 100
                            height: 100
                            x: parent.width - 148
                            y: -48
                            preferredRendererType: controller.hardwareAccelerated ? Shape.CurveRenderer : Shape.GeometryRenderer
                            transform: Scale { xScale: 2.15; yScale: 2.15 }

                            ShapePath {
                                strokeColor: "transparent"
                                strokeWidth: 0
                                fillColor: theme.meshBlob
                                PathSvg { path: dashRoot.cookie12Svg }
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 18
                        anchors.topMargin: 15
                        anchors.bottomMargin: 15
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                NetIcon {
                                    name: "peers"
                                    size: 16
                                    color: theme.meshAccent
                                }

                                Text {
                                    text: "组网"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    font.weight: Font.Bold
                                }

                                UiControls.NetBadge {
                                    labelText: controller.meshStandby
                                        ? "局域网待机"
                                        : (controller.meshRunningCount > 0
                                            ? (controller.meshRunningCount + " 实例运行中")
                                            : "未启动")
                                    dotColor: dashRoot.meshDotColor()
                                    bgColor: dashRoot.meshActive ? theme.meshAccentSoft : theme.cardSurface
                                    textColor: dashRoot.meshActive ? theme.meshAccent : theme.text
                                    boldText: true
                                    maxLabelWidth: 130
                                }
                            }

                            // Virtual IP (click to copy)
                            Item {
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                implicitHeight: meshIpRow.implicitHeight

                                RowLayout {
                                    id: meshIpRow
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    spacing: 6

                                    Text {
                                        Layout.fillWidth: true
                                        text: dashRoot.meshVirtualIp.length > 0
                                            ? dashRoot.meshVirtualIp
                                            : (controller.meshStandby ? "局域网直连待机" : "未分配虚拟 IP")
                                        color: theme.text
                                        font.pixelSize: dashRoot.meshVirtualIp.length > 0 ? theme.fontSizeHero : 22
                                        font.weight: Font.Bold
                                        font.family: dashRoot.meshVirtualIp.length > 0 ? "Consolas" : Qt.application.font.family
                                        elide: Text.ElideRight
                                    }

                                    NetIcon {
                                        visible: dashRoot.meshVirtualIp.length > 0 && meshIpMouse.containsMouse
                                        name: "copy"
                                        size: 15
                                        color: theme.meshAccent
                                    }
                                }

                                MouseArea {
                                    id: meshIpMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: dashRoot.meshVirtualIp.length > 0
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: controller.copyText(dashRoot.meshVirtualIp)
                                }
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 18

                                ColumnLayout {
                                    spacing: 2
                                    Text {
                                        text: "在线 · P2P"
                                        color: theme.faint
                                        font.pixelSize: theme.fontSizeCaption
                                    }
                                    Text {
                                        text: dashRoot.meshPeerTotal + " 节点 · " + controller.meshP2pCount + " P2P"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        text: "NAT · 实例"
                                        color: theme.faint
                                        font.pixelSize: theme.fontSizeCaption
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: (dashRoot.meshNatType.length > 0 ? dashRoot.meshNatType : "--")
                                            + (dashRoot.meshInstName.length > 0 ? (" · " + dashRoot.meshInstName) : "")
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }

                        UiControls.NetScallopedFab {
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: 74
                            implicitHeight: 74
                            active: dashRoot.meshActive
                            busy: controller.busy
                            accentColor: theme.meshAccent
                            idleColor: theme.meshAccentSoft
                            iconColor: theme.meshAccentText
                            idleIconColor: theme.meshAccent
                            onClicked: dashRoot.togglePrimaryMesh()
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Row 2 (56px): Quick Proxy Controls (1.35) + Synergy Route Card (1)
            // -----------------------------------------------------------------
            Row {
                Layout.fillWidth: true
                height: 56
                spacing: dashRoot.gap

                // Left: Outbound Mode + System Proxy + TUN
                UiControls.NetCard {
                    width: dashRoot.r2LeftW
                    height: 56
                    elevated: true
                    customRadius: 20

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 14
                        spacing: 12

                        UiControls.NetSegmentedBar {
                            Layout.preferredWidth: Math.min(204, Math.floor(dashRoot.r2LeftW * 0.42))
                            compact: true
                            enabled: !controller.busy
                            currentValue: controller.proxyOutboundMode || "rule"
                            options: [
                                { value: "rule", label: "规则" },
                                { value: "global", label: "全局" },
                                { value: "direct", label: "直连" }
                            ]
                            onActivated: (val) => controller.setProxyOutboundMode(String(val))
                        }

                        Rectangle {
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 22
                            color: theme.hairline
                        }

                        RowLayout {
                            spacing: 8
                            Text {
                                text: "系统代理"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }
                            UiControls.NetSwitch {
                                id: sysProxySw
                                enabled: !controller.busy
                                onToggled: controller.setSystemProxyEnabled(checked)
                                Binding {
                                    target: sysProxySw
                                    property: "checked"
                                    value: controller.systemProxyEnabled
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        RowLayout {
                            spacing: 8
                            Text {
                                text: "TUN"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }
                            UiControls.NetSwitch {
                                id: tunSw
                                enabled: !controller.busy
                                onToggled: controller.setTunEnabled(checked)
                                Binding {
                                    target: tunSw
                                    property: "checked"
                                    value: controller.tunEnabled
                                }
                            }
                        }
                    }
                }

                // Right: Synergy Anti-Conflict Route Card (Clickable -> Tools/Network)
                UiControls.NetCard {
                    width: dashRoot.r2RightW
                    height: 56
                    elevated: true
                    interactive: true
                    hovered: synergyMouse.containsMouse
                    customRadius: 20

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 14
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: theme.rounded ? 16 : 0
                            color: controller.autoSyncMeshRoutes ? theme.meshAccentSoft : theme.cardSurface

                            NetIcon {
                                anchors.centerIn: parent
                                name: "link"
                                size: 16
                                color: controller.autoSyncMeshRoutes ? theme.meshAccent : theme.subtext
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                text: controller.autoSyncMeshRoutes ? "路由防冲突已协同" : "路由防冲突未启用"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                text: controller.autoSyncMeshRoutes
                                    ? ("自动排除 " + dashRoot.meshCidrsList.length + " 条 EasyTier 网段")
                                    : "点击前往工具页开启自动网段同步"
                                color: controller.autoSyncMeshRoutes ? theme.meshAccent : theme.faint
                                font.pixelSize: theme.fontSizeCaption
                                elide: Text.ElideRight
                            }
                        }

                        NetIcon {
                            name: "chevron_right"
                            size: 16
                            color: theme.subtext
                        }
                    }

                    MouseArea {
                        id: synergyMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: controller.openPage(5, "network")
                    }
                }
            }

            // -----------------------------------------------------------------
            // Row 3 (136px): Upload + Download + Dual Connectivity + Combined RAM
            // -----------------------------------------------------------------
            Row {
                Layout.fillWidth: true
                height: 136
                spacing: dashRoot.gap

                // Card 1: Upload Speed Sparkline
                UiControls.NetCard {
                    width: dashRoot.colW
                    height: 136
                    elevated: true
                    customRadius: 22

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 15
                        anchors.rightMargin: 15
                        anchors.topMargin: 12
                        anchors.bottomMargin: 8
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            NetIcon { name: "up"; size: 14; color: theme.chartUpload }
                            Text {
                                text: "上传"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: controller.totalUpText || "0 B"
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                                elide: Text.ElideRight
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: controller.upSpeedText || "0 B/s"
                            color: theme.text
                            font.pixelSize: 19
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Item { Layout.fillHeight: true }

                        UiControls.NetSparkline {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 48
                            samples: controller.upHistory
                            lineColor: theme.chartUpload
                        }
                    }
                }

                // Card 2: Download Speed Sparkline
                UiControls.NetCard {
                    width: dashRoot.colW
                    height: 136
                    elevated: true
                    customRadius: 22

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 15
                        anchors.rightMargin: 15
                        anchors.topMargin: 12
                        anchors.bottomMargin: 8
                        spacing: 2

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            NetIcon { name: "down"; size: 14; color: theme.chartDownload }
                            Text {
                                text: "下载"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: controller.totalDownText || "0 B"
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                                elide: Text.ElideRight
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: controller.downSpeedText || "0 B/s"
                            color: theme.text
                            font.pixelSize: 19
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Item { Layout.fillHeight: true }

                        UiControls.NetSparkline {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 48
                            samples: controller.downHistory
                            lineColor: theme.chartDownload
                        }
                    }
                }

                // Card 3: Dual-Engine Connectivity (Tap to retest)
                UiControls.NetCard {
                    width: dashRoot.colW
                    height: 136
                    elevated: true
                    customRadius: 22

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        enabled: !controller.busy
                        onClicked: controller.testConnectivity()
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 15
                        anchors.rightMargin: 13
                        anchors.topMargin: 11
                        anchors.bottomMargin: 12
                        spacing: 5

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            NetIcon { name: "bolt"; size: 14; color: theme.subtext }
                            Text {
                                Layout.fillWidth: true
                                text: "连通性"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            UiControls.NetIconButton {
                                iconName: "refresh"
                                iconSize: 13
                                buttonSize: 24
                                iconColor: theme.subtext
                                tooltipText: "测试连通性"
                                enabled: !controller.busy
                                onClicked: controller.testConnectivity()
                            }
                        }

                        Item { Layout.fillHeight: true }

                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; text: "Google"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                            Text {
                                text: dashRoot.latencyText(controller.googleDelayMs)
                                color: dashRoot.latencyColor(controller.googleDelayMs)
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                font.family: "Consolas"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; text: "GitHub"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                            Text {
                                text: dashRoot.latencyText(controller.githubDelayMs)
                                color: dashRoot.latencyColor(controller.githubDelayMs)
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                font.family: "Consolas"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; text: "EasyTier"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                            Text {
                                text: controller.meshStandby
                                    ? "待机"
                                    : (controller.meshRunningCount > 0 ? (controller.meshP2pCount + " P2P") : "离线")
                                color: dashRoot.meshDotColor()
                                font.pixelSize: theme.fontSizeCaption
                                font.weight: Font.Bold
                            }
                        }
                    }
                }

                // Card 4: Combined Dual-Engine Memory (UI / Proxy / Mesh)
                UiControls.NetCard {
                    width: dashRoot.colLastW
                    height: 136
                    elevated: true
                    customRadius: 22

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 15
                        anchors.rightMargin: 15
                        anchors.topMargin: 12
                        anchors.bottomMargin: 12
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            NetIcon { name: "memory"; size: 14; color: theme.subtext }
                            Text {
                                Layout.fillWidth: true
                                text: "内存"
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            Text {
                                text: (controller.totalMemoryMb > 0 ? controller.totalMemoryMb.toFixed(0) : "0") + " MB"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                font.family: "Consolas"
                            }
                        }

                        Item { Layout.fillHeight: true }

                        // 3-Segment Combined Memory Bar
                        Rectangle {
                            id: memBarTrack
                            Layout.fillWidth: true
                            Layout.preferredHeight: 8
                            radius: theme.rounded ? 4 : 0
                            color: theme.insetSurface
                            clip: true

                            Row {
                                anchors.fill: parent
                                spacing: 0

                                Rectangle {
                                    width: Math.floor(memBarTrack.width * dashRoot.memUiRatio)
                                    height: parent.height
                                    color: theme.subtext
                                }

                                Rectangle {
                                    width: Math.floor(memBarTrack.width * dashRoot.memProxyRatio)
                                    height: parent.height
                                    color: theme.accentFill
                                }

                                Rectangle {
                                    width: Math.max(0, Math.floor(memBarTrack.width * dashRoot.memMeshRatio))
                                    height: parent.height
                                    color: theme.meshAccent
                                }
                            }
                        }

                        // Compact 3-Engine Legend
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Rectangle { width: 6; height: 6; radius: 3; color: theme.subtext }
                                Text { Layout.fillWidth: true; text: "界面 UI"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                                Text { text: controller.uiMemoryMb.toFixed(0) + " MB"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption; font.family: "Consolas" }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Rectangle { width: 6; height: 6; radius: 3; color: theme.accentFill }
                                Text { Layout.fillWidth: true; text: "代理内核"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                                Text { text: controller.proxyMemoryMb.toFixed(0) + " MB"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption; font.family: "Consolas" }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Rectangle { width: 6; height: 6; radius: 3; color: theme.meshAccent }
                                Text { Layout.fillWidth: true; text: "组网后台"; color: theme.faint; font.pixelSize: theme.fontSizeCaption }
                                Text { text: controller.meshMemoryMb.toFixed(0) + " MB"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption; font.family: "Consolas" }
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Row 4 (Fill Height, 3 : 2): Live Connections / Mesh Peers + Groups & Subnets
            // -----------------------------------------------------------------
            Row {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: dashRoot.gap

                // Left Card: Switchable Live Connections & Mesh Peers
                UiControls.NetCard {
                    width: dashRoot.r4LeftW
                    height: parent.height
                    elevated: true
                    customRadius: 22

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            UiControls.NetSegmentedBar {
                                Layout.preferredWidth: 196
                                compact: true
                                currentIndex: dashRoot.bottomListTab
                                items: ["实时连接", "组网节点"]
                                activeColor: dashRoot.bottomListTab === 1 ? theme.meshAccent : theme.accentFill
                                activeTextColor: dashRoot.bottomListTab === 1 ? theme.meshAccentText : theme.accentText
                                onActivated: (idx) => { dashRoot.bottomListTab = Number(idx) }
                            }

                            Text {
                                text: dashRoot.bottomListTab === 0
                                    ? (controller.proxyConnectionsCount + " 条")
                                    : (dashRoot.meshPeerTotal + " 个")
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                                font.family: "Consolas"
                            }

                            Item { Layout.fillWidth: true }

                            UiControls.NetButton {
                                compact: true
                                subtleStyle: true
                                text: dashRoot.bottomListTab === 0 ? "全部连接" : "管理节点"
                                onClicked: controller.openPage(dashRoot.bottomListTab === 0 ? 4 : 2)
                            }
                        }

                        // Tab 0: Virtualized Live Connections
                        Item {
                            visible: dashRoot.bottomListTab === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            Text {
                                visible: controller.connectionModel.count === 0
                                anchors.centerIn: parent
                                text: controller.proxyRunning ? "暂无活跃代理连接" : "代理内核待机中"
                                color: theme.faint
                                font.pixelSize: theme.fontSizeSmall
                            }

                            ListView {
                                visible: controller.connectionModel.count > 0
                                anchors.fill: parent
                                clip: true
                                reuseItems: true
                                model: controller.connectionModel
                                spacing: 2
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 5 }

                                delegate: Rectangle {
                                    id: dashConnRow
                                    required property int index
                                    required property string processName
                                    required property string host
                                    required property string chains
                                    required property string downloadText

                                    readonly property bool isMeshChain: dashRoot.isDirectOrMeshChain(chains, host)

                                    width: ListView.view ? Math.max(0, ListView.view.width - 6) : 0
                                    height: 34
                                    radius: theme.rounded ? 9 : 0
                                    color: index % 2 === 0 ? theme.cardSurface : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            Layout.preferredWidth: 88
                                            text: dashConnRow.processName || "-"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: dashConnRow.host || "-"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            font.family: "Consolas"
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.preferredWidth: 92
                                            text: dashConnRow.chains || "-"
                                            color: dashConnRow.isMeshChain ? theme.meshAccent : theme.accent
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: dashConnRow.isMeshChain ? Font.Bold : Font.Normal
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.preferredWidth: 64
                                            horizontalAlignment: Text.AlignRight
                                            text: dashConnRow.downloadText || "0 B"
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                            font.family: "Consolas"
                                        }
                                    }
                                }
                            }
                        }

                        // Tab 1: Virtualized Mesh Peers
                        Item {
                            visible: dashRoot.bottomListTab === 1
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            Text {
                                visible: controller.peerModel.count === 0
                                anchors.centerIn: parent
                                text: controller.meshStandby
                                    ? "局域网环境，组网已智能待机"
                                    : (controller.meshRunningCount > 0 ? "正在发现对等节点…" : "暂无在线组网节点")
                                color: theme.faint
                                font.pixelSize: theme.fontSizeSmall
                            }

                            ListView {
                                visible: controller.peerModel.count > 0
                                anchors.fill: parent
                                clip: true
                                reuseItems: true
                                model: controller.peerModel
                                spacing: 2
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 5 }

                                delegate: Rectangle {
                                    id: dashPeerRow
                                    required property int index
                                    required property bool isSelf
                                    required property string hostname
                                    required property string ipv4
                                    required property string routeType
                                    required property string latencyText

                                    width: ListView.view ? Math.max(0, ListView.view.width - 6) : 0
                                    height: 34
                                    radius: theme.rounded ? 9 : 0
                                    color: index % 2 === 0 ? theme.cardSurface : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            text: (dashPeerRow.hostname || "未命名") + (dashPeerRow.isSelf ? " (本机)" : "")
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: dashPeerRow.isSelf ? Font.Bold : Font.Normal
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.preferredWidth: 108
                                            text: dashPeerRow.ipv4 || "--"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            font.family: "Consolas"
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.preferredWidth: 74
                                            text: dashPeerRow.isSelf ? "本机" : (dashPeerRow.routeType || "--")
                                            color: dashRoot.routeToneColor(dashPeerRow.routeType, dashPeerRow.isSelf)
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.preferredWidth: 58
                                            horizontalAlignment: Text.AlignRight
                                            text: dashPeerRow.isSelf ? "-" : (dashPeerRow.latencyText || "--")
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                            font.family: "Consolas"
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Right Card: Proxy Groups Shortcut + Dynamic Mesh Subnet Routes
                UiControls.NetCard {
                    width: dashRoot.r4RightW
                    height: parent.height
                    elevated: true
                    customRadius: 22

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            NetIcon { name: "layers"; size: 15; color: theme.subtext }
                            Text {
                                Layout.fillWidth: true
                                text: "策略组与放行子网"
                                color: theme.text
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            UiControls.NetIconButton {
                                iconName: "chevron_right"
                                iconSize: 15
                                buttonSize: 26
                                iconColor: theme.subtext
                                tooltipText: "打开代理策略组"
                                onClicked: controller.openPage(1)
                            }
                        }

                        // Top: Proxy Groups List
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            Text {
                                visible: controller.proxyGroupModel.count === 0
                                anchors.centerIn: parent
                                text: "暂无策略组"
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                            }

                            ListView {
                                visible: controller.proxyGroupModel.count > 0
                                anchors.fill: parent
                                clip: true
                                reuseItems: true
                                model: controller.proxyGroupModel
                                spacing: 4
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 4 }

                                delegate: Rectangle {
                                    id: grpRow
                                    required property string name
                                    required property string current
                                    required property string monogram

                                    width: ListView.view ? Math.max(0, ListView.view.width - 4) : 0
                                    height: 34
                                    radius: theme.rounded ? 10 : 0
                                    color: grpRowMouse.containsMouse ? theme.insetSurface : theme.cardSurface
                                    Behavior on color { ColorAnimation { duration: 90 } }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Rectangle {
                                            Layout.preferredWidth: 22
                                            Layout.preferredHeight: 22
                                            radius: 11
                                            color: theme.accentSoft

                                            Text {
                                                anchors.centerIn: parent
                                                text: grpRow.monogram || "P"
                                                color: theme.accent
                                                font.pixelSize: theme.fontSizeCaption
                                                font.weight: Font.Bold
                                            }
                                        }

                                        Text {
                                            Layout.preferredWidth: 74
                                            text: grpRow.name || ""
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeCaption
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignRight
                                            text: grpRow.current || "-"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            elide: Text.ElideRight
                                        }
                                    }

                                    MouseArea {
                                        id: grpRowMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            controller.selectProxyGroup(grpRow.name)
                                            controller.openPage(1)
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: theme.hairline
                        }

                        // Bottom: Synced EasyTier CIDRs strip
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    Layout.fillWidth: true
                                    text: "EasyTier 放行网段"
                                    color: theme.faint
                                    font.pixelSize: theme.fontSizeCaption
                                    font.weight: Font.Bold
                                }
                                Text {
                                    text: dashRoot.meshCidrsList.length + " 条"
                                    color: theme.meshAccent
                                    font.pixelSize: theme.fontSizeCaption
                                    font.weight: Font.Bold
                                    font.family: "Consolas"
                                }
                            }

                            Flow {
                                visible: dashRoot.meshCidrsList.length > 0
                                Layout.fillWidth: true
                                spacing: 5

                                Repeater {
                                    model: dashRoot.meshCidrsList.slice(0, 6)
                                    delegate: UiControls.NetBadge {
                                        required property var modelData
                                        tone: "mesh"
                                        compact: true
                                        text: String(modelData)
                                    }
                                }
                            }

                            Text {
                                visible: dashRoot.meshCidrsList.length === 0
                                text: "暂无动态子网，启动组网后自动同步"
                                color: theme.faint
                                font.pixelSize: theme.fontSizeCaption
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Global Scene LiveStatus Floating Popover (336px)
    // =========================================================================
    Popup {
        id: scenePopup
        x: Math.max(12, Math.floor(dashRoot.width - width - dashRoot.padH - 44))
        y: 52
        width: Math.max(320, Math.min(344, dashRoot.width - 32))
        padding: 16
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: UiControls.NetCard {
            elevated: true
            customRadius: 20
            color: theme.surface
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: "全局场景联动"
                    color: theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                }

                Item { Layout.fillWidth: true }

                UiControls.NetBadge {
                    labelText: controller.sceneLabel || "未知场景"
                    dotColor: dashRoot.sceneDotColor()
                    bgColor: theme.cardSurface
                    textColor: theme.text
                    boldText: true
                }
            }

            Text {
                visible: String(controller.sceneReason || "").length > 0
                Layout.fillWidth: true
                text: controller.sceneReason || ""
                color: theme.subtext
                font.pixelSize: theme.fontSizeCaption
                wrapMode: Text.WordWrap
            }

            // Dual Engine Status Summary Box
            UiControls.NetCard {
                Layout.fillWidth: true
                blockTone: true
                customRadius: 14
                implicitHeight: dualStatusCol.implicitHeight + 20

                ColumnLayout {
                    id: dualStatusCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 7

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle { width: 7; height: 7; radius: 3.5; color: dashRoot.proxyDotColor() }
                        Text { text: "代理"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption; font.weight: Font.Bold }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            text: (controller.proxyTierLabel || "待机")
                                + (controller.proxySourceLabel.length > 0 ? (" · " + controller.proxySourceLabel) : "")
                            color: theme.text
                            font.pixelSize: theme.fontSizeCaption
                            elide: Text.ElideRight
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle { width: 7; height: 7; radius: 3.5; color: dashRoot.meshDotColor() }
                        Text { text: "组网"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption; font.weight: Font.Bold }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            text: controller.meshStandby
                                ? "局域网智能待机"
                                : (controller.meshRunningCount + " / " + controller.meshTotalCount + " 运行中")
                            color: theme.text
                            font.pixelSize: theme.fontSizeCaption
                            elide: Text.ElideRight
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        NetIcon { name: "link"; size: 12; color: controller.autoSyncMeshRoutes ? theme.meshAccent : theme.faint }
                        Text {
                            Layout.fillWidth: true
                            text: controller.autoSyncMeshRoutes
                                ? ("防冲突已排除 " + dashRoot.meshCidrsList.length + " 条组网子网")
                                : "路由自动同步已暂停"
                            color: controller.autoSyncMeshRoutes ? theme.meshAccent : theme.faint
                            font.pixelSize: theme.fontSizeCaption
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            // Global Manual Override Segmented Bar
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5

                Text {
                    text: "运行模式覆写"
                    color: theme.faint
                    font.pixelSize: theme.fontSizeCaption
                    font.weight: Font.Bold
                }

                UiControls.NetSegmentedBar {
                    Layout.fillWidth: true
                    compact: true
                    enabled: !controller.busy
                    currentValue: controller.sceneOverride || "auto"
                    options: [
                        { value: "auto", label: "全自动" },
                        { value: "proxy_only", label: "仅代理" },
                        { value: "mesh_only", label: "仅组网" },
                        { value: "standby", label: "双待机" }
                    ]
                    onActivated: (val) => controller.setSceneOverride(String(val))
                }
            }

            // Bottom Actions
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                UiControls.NetButton {
                    compact: true
                    tonalStyle: true
                    iconName: "refresh"
                    text: "立即重测"
                    enabled: !controller.busy && !controller.sceneProbing
                    onClicked: controller.triggerSceneCheckNow(true)
                }

                Item { Layout.fillWidth: true }

                UiControls.NetButton {
                    compact: true
                    subtleStyle: true
                    text: "场景规则设置"
                    onClicked: {
                        scenePopup.close()
                        controller.openPage(5, "scene")
                    }
                }
            }
        }
    }
}
