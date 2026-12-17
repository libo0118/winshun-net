import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: meshRoot

    Component.onDestruction: controller.setDialogOpen(false)

    // Subtab: 0 = 节点 (Peers), 1 = 配置 (Form), 2 = TOML
    readonly property int activeSubtab: Number(controller.meshSubtab || 0)

    // =========================================================================
    // Peers Subtab State
    // =========================================================================
    property bool searchOpen: false
    property string routeFilter: "all" // "all" | "p2p" | "relay"
    property string selectedPeerKey: ""
    property var selectedPeerObj: null

    // =========================================================================
    // Config Form & TOML Subtab State
    // =========================================================================
    property bool dirty: false
    property bool showSecret: false
    property bool advancedExpanded: false
    property string validationMsg: ""
    property bool validationOk: true

    property bool loadingToml: false
    property bool tomlDirty: false
    property bool rawModeEnabled: false
    property string tomlValidationText: ""
    property bool tomlValidOk: true

    property bool dRawTomlMode: false
    property string dRawToml: ""
    property string dNetworkingMethod: "public"
    property bool dUseCredentialMode: false
    property bool dDhcp: true
    property var dPeerUrls: []
    property var dListenerUrls: []
    property var dMappedListeners: []
    property var dProxyCidrs: []
    property bool dEnableManualRoutes: false
    property var dRoutes: []
    property var dExitNodes: []
    property bool dEnableSocks5: false
    property bool dEnableVpnPortal: false
    property var dPortForwards: []

    property bool dEnableEncryption: true
    property bool dEnableIpv6: true
    property bool dLatencyFirst: false
    property bool dEnableExitNode: false
    property bool dNoTun: false
    property bool dUseSmoltcp: false
    property bool dDisableP2p: false
    property bool dP2pOnly: false
    property bool dRelayAllPeerRpc: false
    property bool dDisableUdpHolePunching: false
    property bool dDisableTcpHolePunching: false
    property bool dDisableSymHolePunching: false
    property bool dMultiThread: true
    property bool dBindDevice: true
    property bool dEnableKcpProxy: false
    property bool dEnableQuicProxy: false
    property bool dAcceptDns: false
    property bool dPrivateMode: false
    property bool dProxyForwardBySystem: false
    property bool dEnableUdpFec: false

    readonly property var methodValues: ["public", "manual", "standalone"]
    readonly property var methodLabels: ["公共服务器", "手动节点", "独立建网"]
    readonly property int currentMethodIndex: {
        const idx = methodValues.indexOf(dNetworkingMethod)
        return idx >= 0 ? idx : 0
    }

    readonly property var protocolOptions: ["tcp", "udp", "wg", "ws", "wss", "quic"]
    readonly property var encryptionOptions: ["aes-gcm", "aes-256-gcm", "chacha20", "openssl-aes-gcm", "openssl-aes-256-gcm", "openssl-chacha20", "xor"]
    readonly property var compressOptions: ["None", "Zstd"]
    readonly property var compressLabels: ["无压缩 (None)", "Zstd 压缩"]

    readonly property var curProfile: controller.selectedProfile || ({})
    readonly property var curRuntime: controller.selectedRuntime || ({})
    readonly property bool selectedRunning: Boolean(curRuntime.running)
    readonly property bool showStandbyHero: controller.meshStandby && controller.meshRunningCount === 0
    readonly property string currentInstanceName: {
        if (controller.meshDisplayName && String(controller.meshDisplayName).length > 0) {
            return String(controller.meshDisplayName)
        }
        if (curProfile.instanceName && String(curProfile.instanceName).length > 0) {
            return String(curProfile.instanceName)
        }
        if (curProfile.networkName && String(curProfile.networkName).length > 0) {
            return String(curProfile.networkName)
        }
        return "未选择实例"
    }
    readonly property string currentVirtualIp: {
        if (curRuntime.virtualIpv4 && String(curRuntime.virtualIpv4).length > 0) {
            return String(curRuntime.virtualIpv4)
        }
        if (curProfile.ipv4 && String(curProfile.ipv4).length > 0) {
            return String(curProfile.ipv4)
        }
        return ""
    }

    // =========================================================================
    // Helper Functions
    // =========================================================================
    function focusSearch() {
        if (controller.meshSubtab !== 0) {
            controller.meshSubtab = 0
        }
        searchOpen = true
        peerSearchField.forceActiveFocus()
    }

    function handleEscape() {
        if (importTextPopup.visible) {
            importTextPopup.close()
            return true
        }
        if (instanceMenu.visible) {
            instanceMenu.close()
            return true
        }
        if (searchOpen) {
            searchOpen = false
            peerSearchField.text = ""
            controller.peerModel.setFilterText("")
            return true
        }
        return false
    }

    function cloneStringArray(arr) {
        const out = []
        if (Array.isArray(arr)) {
            for (let i = 0; i < arr.length; ++i) out.push(String(arr[i]))
        }
        return out
    }

    function clonePortForwards(arr) {
        const out = []
        if (Array.isArray(arr)) {
            for (let i = 0; i < arr.length; ++i) {
                const pf = arr[i] || ({})
                out.push({
                    proto: String(pf.proto || "tcp"),
                    bindAddr: String(pf.bindAddr || ""),
                    dstAddr: String(pf.dstAddr || "")
                })
            }
        }
        return out
    }

    function cloneMap(obj) {
        const out = {}
        if (!obj) return out
        const keys = Object.keys(obj)
        for (let i = 0; i < keys.length; ++i) out[keys[i]] = obj[keys[i]]
        return out
    }

    function comboIndexOf(list, val) {
        const target = String(val || "")
        for (let i = 0; i < list.length; ++i) {
            if (list[i] === target) return i
        }
        return 0
    }

    function isRelayRoute(routeText) {
        const r = String(routeText || "").toLowerCase()
        return r.indexOf("relay") >= 0 || r.indexOf("中继") >= 0 || r.indexOf("中转") >= 0
    }

    function peerMatchesRouteFilter(isSelfVal, routeText) {
        if (routeFilter === "all") return true
        const relay = isRelayRoute(routeText)
        if (routeFilter === "relay") return !isSelfVal && relay
        return isSelfVal || !relay
    }

    function latencyColor(ms) {
        const n = Number(ms)
        if (!isFinite(n) || n < 0) return theme.faint
        if (n <= 60) return theme.delayGood
        if (n <= 150) return theme.delayWarn
        return theme.delayBad
    }

    function peerKeyFor(p) {
        if (!p) return ""
        return String(p.peerId !== undefined ? p.peerId : "") + "|" + String(p.ipv4 || "") + "|" + String(p.hostname || "")
    }

    function isCidrAutoExcluded(cidr) {
        if (!controller.autoSyncMeshRoutes) return false
        const target = String(cidr || "").trim()
        if (target.length === 0) return false
        const list = controller.dynamicMeshCidrs || []
        for (let i = 0; i < list.length; ++i) {
            if (String(list[i]).trim() === target) return true
        }
        return false
    }

    function syncSelectedPeer() {
        const cnt = controller.peerModel ? controller.peerModel.count : 0
        if (cnt <= 0) {
            selectedPeerKey = ""
            selectedPeerObj = null
            return
        }
        if (selectedPeerKey.length > 0) {
            for (let i = 0; i < cnt; ++i) {
                const item = controller.peerModel.get(i)
                if (peerKeyFor(item) === selectedPeerKey) {
                    selectedPeerObj = item
                    return
                }
            }
        }
        const first = controller.peerModel.get(0)
        selectedPeerObj = first
        selectedPeerKey = peerKeyFor(first)
    }

    function syncFromSelectedProfile() {
        const p = controller.selectedProfile || ({})
        dRawTomlMode = Boolean(p.rawTomlMode)
        dRawToml = p.rawToml ? String(p.rawToml) : ""
        dNetworkingMethod = p.networkingMethod ? String(p.networkingMethod) : "public"
        dUseCredentialMode = Boolean(p.useCredentialMode)
        dDhcp = p.dhcp !== undefined ? Boolean(p.dhcp) : true

        instanceNameField.text = p.instanceName ? String(p.instanceName) : "default"
        hostnameField.text = p.hostname ? String(p.hostname) : ""
        networkNameField.text = p.networkName ? String(p.networkName) : "easytier"
        networkSecretField.text = p.networkSecret ? String(p.networkSecret) : ""
        credentialFileField.text = p.credentialFile ? String(p.credentialFile) : ""
        ipv4Field.text = p.ipv4 ? String(p.ipv4) : ""
        networkLengthField.text = String(p.networkLength !== undefined ? p.networkLength : 24)
        publicServerField.text = p.publicServerUrl ? String(p.publicServerUrl) : "tcp://public.easytier.cn:11010"

        dPeerUrls = cloneStringArray(p.peerUrls)
        dListenerUrls = cloneStringArray(p.listenerUrls)
        dMappedListeners = cloneStringArray(p.mappedListeners)
        dProxyCidrs = cloneStringArray(p.proxyCidrs)

        dEnableManualRoutes = Boolean(p.enableManualRoutes)
        dRoutes = cloneStringArray(p.routes)
        dExitNodes = cloneStringArray(p.exitNodes)

        dEnableSocks5 = Boolean(p.enableSocks5)
        socks5Field.text = p.socks5Proxy ? String(p.socks5Proxy) : "socks5://0.0.0.0:1080"
        devNameField.text = p.devName ? String(p.devName) : ""

        dEnableVpnPortal = Boolean(p.enableVpnPortal)
        vpnListenField.text = p.vpnPortalListen ? String(p.vpnPortalListen) : "0.0.0.0:22022"
        vpnClientNetField.text = p.vpnPortalClientNetwork ? String(p.vpnPortalClientNetwork) : "10.14.14.2/24"

        dPortForwards = clonePortForwards(p.portForwards)

        mtuField.text = String(p.mtu !== undefined ? p.mtu : 1380)
        defaultProtoCombo.currentIndex = comboIndexOf(protocolOptions, p.defaultProtocol || "tcp")
        encAlgoCombo.currentIndex = comboIndexOf(encryptionOptions, p.encryptionAlgorithm || "aes-gcm")
        compressCombo.currentIndex = comboIndexOf(compressOptions, p.dataCompressAlgo || "None")
        relayWhitelistField.text = p.relayNetworkWhitelist !== undefined ? String(p.relayNetworkWhitelist) : "*"

        dEnableEncryption = p.enableEncryption !== undefined ? Boolean(p.enableEncryption) : true
        dEnableIpv6 = p.enableIpv6 !== undefined ? Boolean(p.enableIpv6) : true
        dLatencyFirst = Boolean(p.latencyFirst)
        dEnableExitNode = Boolean(p.enableExitNode)
        dNoTun = Boolean(p.noTun)
        dUseSmoltcp = Boolean(p.useSmoltcp)
        dDisableP2p = Boolean(p.disableP2p)
        dP2pOnly = Boolean(p.p2pOnly)
        dRelayAllPeerRpc = Boolean(p.relayAllPeerRpc)
        dDisableUdpHolePunching = Boolean(p.disableUdpHolePunching)
        dDisableTcpHolePunching = Boolean(p.disableTcpHolePunching)
        dDisableSymHolePunching = Boolean(p.disableSymHolePunching)
        dMultiThread = p.multiThread !== undefined ? Boolean(p.multiThread) : true
        dBindDevice = p.bindDevice !== undefined ? Boolean(p.bindDevice) : true
        dEnableKcpProxy = Boolean(p.enableKcpProxy)
        dEnableQuicProxy = Boolean(p.enableQuicProxy)
        dAcceptDns = Boolean(p.acceptDns)
        dPrivateMode = Boolean(p.privateMode)
        dProxyForwardBySystem = Boolean(p.proxyForwardBySystem)
        dEnableUdpFec = Boolean(p.enableUdpFec)

        dirty = false
        validationMsg = ""
        syncTomlFromProfile()
    }

    function syncTomlFromProfile() {
        const p = controller.selectedProfile || ({})
        loadingToml = true
        rawModeEnabled = Boolean(p.rawTomlMode)
        if (rawModeEnabled && p.rawToml && String(p.rawToml).trim().length > 0) {
            tomlArea.text = String(p.rawToml)
        } else {
            tomlArea.text = controller.generateTomlPreview(p)
        }
        loadingToml = false
        tomlDirty = false
        tomlValidationText = ""
        tomlValidOk = true
    }

    function buildProfileMap() {
        const cur = controller.selectedProfile || ({})
        const netLen = parseInt(networkLengthField.text.trim(), 10)
        const mtuNum = parseInt(mtuField.text.trim(), 10)
        return {
            instanceId: cur.instanceId ? String(cur.instanceId) : controller.selectedInstanceId,
            instanceName: instanceNameField.text.trim().length > 0 ? instanceNameField.text.trim() : "default",
            desiredEnabled: Boolean(cur.desiredEnabled),
            rawTomlMode: false,
            rawToml: "",
            networkingMethod: dNetworkingMethod,
            networkName: networkNameField.text.trim(),
            networkSecret: networkSecretField.text,
            credentialFile: credentialFileField.text.trim(),
            useCredentialMode: dUseCredentialMode,
            hostname: hostnameField.text.trim(),
            dhcp: dDhcp,
            ipv4: ipv4Field.text.trim(),
            networkLength: isNaN(netLen) ? 24 : netLen,
            publicServerUrl: publicServerField.text.trim(),
            peerUrls: cloneStringArray(dPeerUrls),
            listenerUrls: cloneStringArray(dListenerUrls),
            mappedListeners: cloneStringArray(dMappedListeners),
            proxyCidrs: cloneStringArray(dProxyCidrs),
            enableManualRoutes: dEnableManualRoutes,
            routes: cloneStringArray(dRoutes),
            exitNodes: cloneStringArray(dExitNodes),
            enableSocks5: dEnableSocks5,
            socks5Proxy: socks5Field.text.trim(),
            devName: devNameField.text.trim(),
            enableVpnPortal: dEnableVpnPortal,
            vpnPortalListen: vpnListenField.text.trim(),
            vpnPortalClientNetwork: vpnClientNetField.text.trim(),
            portForwards: clonePortForwards(dPortForwards),
            mtu: isNaN(mtuNum) ? 1380 : mtuNum,
            defaultProtocol: protocolOptions[defaultProtoCombo.currentIndex] || "tcp",
            encryptionAlgorithm: encryptionOptions[encAlgoCombo.currentIndex] || "aes-gcm",
            dataCompressAlgo: compressOptions[compressCombo.currentIndex] || "None",
            relayNetworkWhitelist: relayWhitelistField.text.trim(),
            enableEncryption: dEnableEncryption,
            enableIpv6: dEnableIpv6,
            latencyFirst: dLatencyFirst,
            enableExitNode: dEnableExitNode,
            noTun: dNoTun,
            useSmoltcp: dUseSmoltcp,
            disableP2p: dDisableP2p,
            p2pOnly: dP2pOnly,
            relayAllPeerRpc: dRelayAllPeerRpc,
            disableUdpHolePunching: dDisableUdpHolePunching,
            disableTcpHolePunching: dDisableTcpHolePunching,
            disableSymHolePunching: dDisableSymHolePunching,
            multiThread: dMultiThread,
            bindDevice: dBindDevice,
            enableKcpProxy: dEnableKcpProxy,
            enableQuicProxy: dEnableQuicProxy,
            acceptDns: dAcceptDns,
            privateMode: dPrivateMode,
            proxyForwardBySystem: dProxyForwardBySystem,
            enableUdpFec: dEnableUdpFec
        }
    }

    function markDirty() {
        dirty = true
    }

    function validateDraft() {
        const toml = controller.generateTomlPreview(buildProfileMap())
        const res = controller.validateToml(toml)
        validationOk = Boolean(res && res.ok)
        validationMsg = validationOk
            ? "配置校验通过"
            : ("配置无效：" + (res && res.error ? String(res.error) : "未知错误"))
        return validationOk
    }

    function saveDraft(restartIfRunning) {
        if (controller.saveNetworkProfile(buildProfileMap(), restartIfRunning)) {
            dirty = false
            dRawTomlMode = false
            validationOk = true
            validationMsg = restartIfRunning ? "已保存并应用配置" : "配置已保存"
        }
    }

    function addPortForward() {
        const bind = pfBindField.text.trim()
        const dst = pfDstField.text.trim()
        if (bind.length === 0 || dst.length === 0) return
        const next = clonePortForwards(dPortForwards)
        next.push({
            proto: pfProtoCombo.currentIndex === 1 ? "udp" : "tcp",
            bindAddr: bind,
            dstAddr: dst
        })
        dPortForwards = next
        pfBindField.text = ""
        pfDstField.text = ""
        markDirty()
    }

    function removePortForward(idx) {
        const next = []
        for (let i = 0; i < dPortForwards.length; ++i) {
            if (i !== idx) next.push(dPortForwards[i])
        }
        dPortForwards = next
        markDirty()
    }

    function runTomlValidation() {
        const txt = tomlArea.text
        if (txt.trim().length === 0) {
            tomlValidOk = false
            tomlValidationText = "TOML 内容为空"
            return false
        }
        const res = controller.validateToml(txt)
        tomlValidOk = Boolean(res && res.ok)
        tomlValidationText = tomlValidOk
            ? "TOML 校验通过"
            : ("校验失败：" + (res && res.error ? String(res.error) : "无效的 TOML"))
        return tomlValidOk
    }

    function regenerateFromForm() {
        const p = buildProfileMap()
        p.rawTomlMode = false
        p.rawToml = ""
        loadingToml = true
        tomlArea.text = controller.generateTomlPreview(p)
        loadingToml = false
        tomlDirty = true
        runTomlValidation()
    }

    function applyTomlToForm() {
        if (!runTomlValidation()) return
        const res = controller.parseTomlToProfileMap(tomlArea.text)
        if (!res || !res.ok || !res.profile) {
            tomlValidOk = false
            tomlValidationText = "解析失败：" + (res && res.error ? String(res.error) : "格式不兼容")
            return
        }
        const cur = controller.selectedProfile || ({})
        const merged = cloneMap(res.profile)
        if (cur.instanceId) merged.instanceId = cur.instanceId
        merged.desiredEnabled = Boolean(cur.desiredEnabled)
        merged.rawToml = tomlArea.text
        if (controller.saveNetworkProfile(merged, false)) {
            tomlDirty = false
            rawModeEnabled = Boolean(merged.rawTomlMode)
            tomlValidationText = merged.rawTomlMode ? "已保留高级原始 TOML 字段" : "已同步到表单"
            controller.meshSubtab = 1
        }
    }

    function saveToml(restartIfRunning) {
        if (!runTomlValidation()) return
        const cur = controller.selectedProfile || ({})
        let payload = null
        if (rawModeEnabled) {
            payload = cloneMap(cur)
            payload.rawTomlMode = true
            payload.rawToml = tomlArea.text
        } else {
            const parsed = controller.parseTomlToProfileMap(tomlArea.text)
            if (parsed && parsed.ok && parsed.profile) {
                payload = cloneMap(parsed.profile)
                if (cur.instanceId) payload.instanceId = cur.instanceId
                payload.desiredEnabled = Boolean(cur.desiredEnabled)
                payload.rawToml = tomlArea.text
            } else {
                payload = cloneMap(cur)
                payload.rawTomlMode = true
                payload.rawToml = tomlArea.text
            }
        }
        if (controller.saveNetworkProfile(payload, restartIfRunning)) {
            tomlDirty = false
            rawModeEnabled = Boolean(payload.rawTomlMode)
            tomlValidOk = true
            tomlValidationText = restartIfRunning ? "TOML 已保存并应用" : "TOML 已保存"
        }
    }

    function suggestedExportName() {
        const name = instanceNameField.text.trim()
        return (name.length > 0 ? name : "easytier") + ".toml"
    }

    function requestDeleteCurrent() {
        if (controller.selectedInstanceId.length === 0 || controller.meshTotalCount <= 1) return
        if (typeof mainWindow !== "undefined" && mainWindow && typeof mainWindow.requestDeleteInstance === "function") {
            mainWindow.requestDeleteInstance(controller.selectedInstanceId, meshRoot.currentInstanceName)
        } else {
            controller.deleteNetwork(controller.selectedInstanceId)
        }
    }

    function openVpnPortalEntry() {
        if (typeof mainWindow !== "undefined" && mainWindow && typeof mainWindow.openVpnPortal === "function") {
            mainWindow.openVpnPortal(controller.selectedInstanceId)
        }
    }

    Timer {
        id: liveValidateTimer
        interval: 420
        repeat: false
        onTriggered: meshRoot.runTomlValidation()
    }

    onActiveSubtabChanged: {
        if (activeSubtab === 2) {
            if (!dRawTomlMode && dirty) {
                loadingToml = true
                tomlArea.text = controller.generateTomlPreview(buildProfileMap())
                loadingToml = false
                runTomlValidation()
            } else if (!tomlDirty) {
                syncTomlFromProfile()
            }
        }
    }

    Component.onCompleted: {
        syncFromSelectedProfile()
        syncSelectedPeer()
    }

    Connections {
        target: controller
        function onMeshSelectionChanged() {
            meshRoot.syncFromSelectedProfile()
            meshRoot.syncSelectedPeer()
        }
        function onMeshRuntimeChanged() {
            meshRoot.syncSelectedPeer()
        }
    }

    Connections {
        target: controller.peerModel
        function onCountChanged() { meshRoot.syncSelectedPeer() }
        function onModelReset() { meshRoot.syncSelectedPeer() }
        function onDataChanged() { meshRoot.syncSelectedPeer() }
    }

    // Reusable emerald-accent switch/checkbox wrappers
    component MeshFlagSwitch: UiControls.NetSwitch {
        property bool switchValue: false
        signal switchToggled(bool value)
        activeColor: theme.meshAccent
        onToggled: switchToggled(checked)
        Binding on checked { value: switchValue }
    }

    component MeshFlagCheck: UiControls.NetCheckBox {
        property bool flagValue: false
        signal flagToggled(bool value)
        activeColor: theme.meshAccent
        onToggled: flagToggled(checked)
        Binding on checked { value: flagValue }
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

                // Left: Multi-Instance Dropdown Trigger
                Rectangle {
                    id: instTrigger
                    implicitWidth: Math.min(286, instTriggerRow.implicitWidth + 22)
                    implicitHeight: 36
                    radius: theme.rounded ? 18 : 0
                    color: instTriggerMouse.containsMouse || instanceMenu.visible
                        ? theme.surface
                        : "transparent"
                    border.width: instTriggerMouse.containsMouse || instanceMenu.visible ? 1 : 0
                    border.color: theme.cardBorder
                    Behavior on color { ColorAnimation { duration: 90 } }

                    RowLayout {
                        id: instTriggerRow
                        anchors.centerIn: parent
                        width: Math.min(264, implicitWidth)
                        spacing: 7

                        Rectangle {
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            radius: 4
                            color: meshRoot.selectedRunning
                                ? theme.meshAccent
                                : (controller.meshStandby ? theme.delayWarn : theme.faint)
                        }

                        Text {
                            Layout.fillWidth: true
                            text: meshRoot.currentInstanceName
                                + (!controller.remoteMode && meshRoot.currentVirtualIp.length > 0
                                    ? (" · " + meshRoot.currentVirtualIp)
                                    : "")
                            color: theme.text
                            font.pixelSize: theme.fontSizeSection
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        NetIcon {
                            name: "chevron_down"
                            size: 15
                            color: theme.subtext
                        }
                    }

                    MouseArea {
                        id: instTriggerMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const pt = instTrigger.mapToItem(meshRoot, 0, instTrigger.height)
                            instanceMenu.x = Math.max(12, Math.floor(pt.x))
                            instanceMenu.y = Math.floor(pt.y + 4)
                            instanceMenu.open()
                        }
                    }
                }

                UiControls.NetBadge {
                    visible: meshRoot.activeSubtab !== 0 && (meshRoot.activeSubtab === 2 ? meshRoot.tomlDirty : meshRoot.dirty)
                    text: "未保存"
                    tone: "warning"
                    compact: true
                }

                Item { Layout.fillWidth: true }

                // Center: [ 节点 | 配置 | TOML ] Segmented Bar
                UiControls.NetSegmentedBar {
                    Layout.preferredWidth: 216
                    compact: true
                    items: ["节点", "配置", "TOML"]
                    currentIndex: meshRoot.activeSubtab
                    activeColor: theme.meshAccent
                    activeTextColor: theme.meshAccentText
                    onActivated: (idx) => {
                        controller.meshSubtab = Number(idx)
                    }
                }

                Item { Layout.fillWidth: true }

                // Right Contextual Actions: Peers Subtab (0)
                UiControls.NetIconPillGroup {
                    visible: meshRoot.activeSubtab === 0

                    UiControls.NetIconButton {
                        visible: !meshRoot.showStandbyHero
                        iconName: "search"
                        size: 28
                        iconSize: 15
                        active: meshRoot.searchOpen
                        activeColor: theme.meshAccent
                        tooltip: "筛选节点"
                        onClicked: {
                            meshRoot.searchOpen = !meshRoot.searchOpen
                            if (meshRoot.searchOpen) {
                                peerSearchField.forceActiveFocus()
                            } else {
                                peerSearchField.text = ""
                                controller.peerModel.setFilterText("")
                            }
                        }
                    }

                    UiControls.NetIconButton {
                        iconName: "refresh"
                        size: 28
                        iconSize: 15
                        tooltip: "刷新组网状态"
                        enabled: !controller.busy
                        onClicked: controller.refreshNow()
                    }
                }

                UiControls.NetButton {
                    visible: meshRoot.activeSubtab === 0 && !meshRoot.showStandbyHero && controller.selectedInstanceId.length > 0
                    compact: true
                    pill: true
                    subtleStyle: true
                    iconName: "vpn"
                    text: "Portal"
                    onClicked: meshRoot.openVpnPortalEntry()
                }

                UiControls.NetButton {
                    visible: meshRoot.activeSubtab === 0
                    compact: true
                    pill: true
                    meshStyle: !meshRoot.selectedRunning
                    dangerStyle: meshRoot.selectedRunning
                    iconName: meshRoot.selectedRunning ? "pause" : "play"
                    text: meshRoot.selectedRunning
                        ? "停止"
                        : (controller.meshStandby ? "强制启动" : "启动")
                    enabled: !controller.busy && (controller.meshStandby || controller.selectedInstanceId.length > 0)
                    onClicked: {
                        if (controller.meshStandby && !meshRoot.selectedRunning) {
                            controller.setSceneOverride("mesh_only")
                        } else {
                            controller.toggleNetwork(controller.selectedInstanceId, !meshRoot.selectedRunning)
                        }
                    }
                }

                // Right Contextual Actions: Config (1) / TOML (2)
                UiControls.NetButton {
                    visible: meshRoot.activeSubtab !== 0
                    compact: true
                    pill: true
                    subtleStyle: true
                    text: "校验"
                    enabled: !controller.busy
                    onClicked: meshRoot.activeSubtab === 2 ? meshRoot.runTomlValidation() : meshRoot.validateDraft()
                }

                UiControls.NetButton {
                    visible: meshRoot.activeSubtab !== 0
                    compact: true
                    pill: true
                    tonalStyle: true
                    text: "保存"
                    enabled: !controller.busy && controller.selectedInstanceId.length > 0
                    onClicked: meshRoot.activeSubtab === 2 ? meshRoot.saveToml(false) : meshRoot.saveDraft(false)
                }

                UiControls.NetButton {
                    visible: meshRoot.activeSubtab !== 0
                    compact: true
                    pill: true
                    meshStyle: true
                    text: "保存并应用"
                    enabled: !controller.busy && controller.selectedInstanceId.length > 0
                    onClicked: meshRoot.activeSubtab === 2 ? meshRoot.saveToml(true) : meshRoot.saveDraft(true)
                }
            }
        }

        // =====================================================================
        // Body Stack: Subtab 0 (Peers) | Subtab 1 (Config) | Subtab 2 (TOML)
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // =================================================================
            // SUBTAB 0: 节点 (Peers 62% / 38% Virtualized Split)
            // =================================================================
            ColumnLayout {
                visible: meshRoot.activeSubtab === 0
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.topMargin: 4
                anchors.bottomMargin: 18
                spacing: 12

                // Dedicated Standby Center Hero Card (replaces empty 2-column split in LAN standby)
                Item {
                    visible: meshRoot.showStandbyHero
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    UiControls.NetCard {
                        anchors.centerIn: parent
                        width: Math.max(320, Math.min(640, parent.width - 16))
                        implicitHeight: standbyCardCol.implicitHeight + 52
                        elevated: true
                        customRadius: 24

                        ColumnLayout {
                            id: standbyCardCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 26
                            spacing: 18

                            // Top Icon + Title + Subtitle
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 56
                                    Layout.preferredHeight: 56
                                    radius: theme.rounded ? 18 : 0
                                    color: theme.meshAccentSoft

                                    NetIcon {
                                        anchors.centerIn: parent
                                        name: "peers"
                                        size: 26
                                        color: theme.meshAccent
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: "当前在「" + (controller.sceneLabel || "信任内网") + "」自动待机"
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeTitle
                                    font.weight: Font.Bold
                                    wrapMode: Text.WordWrap
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: controller.sceneReason || "局域网直连已就绪，离开信任内网后将自动拉起 EasyTier 组网"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    wrapMode: Text.WordWrap
                                }
                            }

                            // 3 Horizontal Info Capsules
                            GridLayout {
                                Layout.fillWidth: true
                                columns: parent.width >= 480 ? 3 : 1
                                columnSpacing: 10
                                rowSpacing: 10

                                UiControls.NetCard {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    blockTone: true
                                    customRadius: 14
                                    implicitHeight: cap1Col.implicitHeight + 20

                                    ColumnLayout {
                                        id: cap1Col
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 4

                                        Text {
                                            text: "配置状态"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: controller.meshConfigSummary || controller.meshDisplayName || "已就绪"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSmall
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                UiControls.NetCard {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    blockTone: true
                                    customRadius: 14
                                    implicitHeight: cap2Col.implicitHeight + 20

                                    ColumnLayout {
                                        id: cap2Col
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 4

                                        Text {
                                            text: "子进程内存"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: controller.meshWorkerRunning
                                                ? ("运行中 · " + Number(controller.meshMemoryMb || 0).toFixed(1) + " MB")
                                                : "已退出 · 0 MB"
                                            color: theme.meshAccent
                                            font.pixelSize: theme.fontSizeSmall
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                UiControls.NetCard {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    blockTone: true
                                    customRadius: 14
                                    implicitHeight: cap3Col.implicitHeight + 20

                                    ColumnLayout {
                                        id: cap3Col
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 4

                                        Text {
                                            text: "触发机制"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: "离开内网自动恢复"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSmall
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }

                            // Bottom Dual Action Buttons
                            RowLayout {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.topMargin: 2
                                spacing: 10

                                UiControls.NetButton {
                                    meshStyle: true
                                    pill: true
                                    iconName: "play"
                                    text: "立即强制启动组网"
                                    enabled: !controller.busy
                                    onClicked: controller.setSceneOverride("mesh_only")
                                }

                                UiControls.NetButton {
                                    tonalStyle: true
                                    pill: true
                                    iconName: "server"
                                    text: "查看远程配置"
                                    onClicked: controller.openPage(5, "remote")
                                }
                            }
                        }
                    }
                }

                // Error Banner (only when not showing standby hero)
                UiControls.NetCard {
                    visible: !meshRoot.showStandbyHero && !controller.ffiLoaded && controller.ffiErrorText.length > 0
                    Layout.fillWidth: true
                    blockTone: true
                    customRadius: 14
                    implicitHeight: meshNoticeRow.implicitHeight + 16

                    RowLayout {
                        id: meshNoticeRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 10

                        NetIcon {
                            name: "warning"
                            size: 16
                            color: theme.delayBad
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "EasyTier Worker 状态异常：" + controller.ffiErrorText
                            color: theme.subtext
                            font.pixelSize: theme.fontSizeSmall
                            elide: Text.ElideRight
                        }
                    }
                }

                // Optional Search + Route Filter Strip
                RowLayout {
                    visible: !meshRoot.showStandbyHero && meshRoot.searchOpen
                    Layout.fillWidth: true
                    spacing: 10

                    UiControls.NetTextField {
                        id: peerSearchField
                        Layout.fillWidth: true
                        placeholderText: "搜索主机名、虚拟 IP、子网 CIDR…"
                        onTextChanged: controller.peerModel.setFilterText(text)
                    }

                    UiControls.NetSegmentedBar {
                        Layout.preferredWidth: 220
                        compact: true
                        currentValue: meshRoot.routeFilter
                        activeColor: theme.meshAccent
                        activeTextColor: theme.meshAccentText
                        options: [
                            { value: "all", label: "全部" },
                            { value: "p2p", label: "直连" },
                            { value: "relay", label: "中继" }
                        ]
                        onActivated: (val) => { meshRoot.routeFilter = String(val) }
                    }
                }

                // 62% / 38% Main Split
                GridLayout {
                    visible: !meshRoot.showStandbyHero
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: meshRoot.width >= 760 ? 2 : 1
                    columnSpacing: 14
                    rowSpacing: 12

                    // Left 62%: Peer List Card
                    UiControls.NetCard {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: meshRoot.width >= 760 ? 62 : 1
                        elevated: true
                        customRadius: 20

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: "对等节点"
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeSection
                                    font.weight: Font.Bold
                                }

                                UiControls.NetBadge {
                                    text: controller.peerModel.count + " 节点"
                                    tone: "mesh"
                                    compact: true
                                }

                                UiControls.NetBadge {
                                    visible: controller.meshP2pCount > 0
                                    text: "P2P " + controller.meshP2pCount
                                    tone: "success"
                                    compact: true
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    visible: meshRoot.selectedRunning
                                    text: "↑ " + controller.meshTxRateText + "  ↓ " + controller.meshRxRateText
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeCaption
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                // Empty State
                                ColumnLayout {
                                    visible: controller.peerModel.count === 0
                                    anchors.centerIn: parent
                                    spacing: 8

                                    NetIcon {
                                        Layout.alignment: Qt.AlignHCenter
                                        name: "peers"
                                        size: 30
                                        color: theme.faint
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: meshRoot.selectedRunning ? "正在发现对等节点…" : "当前组网实例未运行"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                        font.weight: Font.Bold
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: meshRoot.selectedRunning
                                            ? "等待其他设备接入同一网络后将自动显示"
                                            : "点击右上角「启动」或在配置页完善参数后应用"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeSmall
                                    }
                                }

                                // Virtualized Peer ListView
                                ListView {
                                    id: peerListView
                                    visible: controller.peerModel.count > 0
                                    anchors.fill: parent
                                    clip: true
                                    reuseItems: true
                                    spacing: 6
                                    model: controller.peerModel
                                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                                    delegate: Rectangle {
                                        id: peerRow
                                        required property int index
                                        required property var peerId
                                        required property bool isSelf
                                        required property bool isPublicServer
                                        required property string ipv4
                                        required property string hostname
                                        required property string version
                                        required property int cost
                                        required property string routeType
                                        required property string tunnelProto
                                        required property double latencyMs
                                        required property string latencyText
                                        required property string lossRateText
                                        required property string txText
                                        required property string rxText
                                        required property string natType
                                        required property var proxyCidrs

                                        readonly property bool relayRoute: meshRoot.isRelayRoute(routeType)
                                        readonly property bool passesFilter: meshRoot.peerMatchesRouteFilter(isSelf, routeType)
                                        readonly property string rowKey: String(peerId) + "|" + String(ipv4 || "") + "|" + String(hostname || "")
                                        readonly property bool isSelectedRow: meshRoot.selectedPeerKey === rowKey

                                        visible: passesFilter
                                        width: ListView.view ? Math.max(0, ListView.view.width - 8) : 300
                                        height: passesFilter ? 58 : 0
                                        radius: theme.rounded ? 14 : 0
                                        color: isSelectedRow
                                            ? theme.meshAccentSoft
                                            : (peerRowMouse.containsMouse ? theme.hover : theme.cardSurface)
                                        border.width: isSelectedRow ? 1.5 : 0
                                        border.color: isSelectedRow ? theme.meshAccent : "transparent"

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            spacing: 10

                                            Rectangle {
                                                Layout.preferredWidth: 8
                                                Layout.preferredHeight: 8
                                                radius: 4
                                                color: peerRow.isSelf
                                                    ? theme.meshAccent
                                                    : (peerRow.relayRoute ? theme.delayWarn : theme.delayGood)
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 6

                                                    Text {
                                                        Layout.fillWidth: true
                                                        text: peerRow.hostname.length > 0 ? peerRow.hostname : ("Peer #" + String(peerRow.peerId))
                                                        color: theme.text
                                                        font.pixelSize: theme.fontSizeBody
                                                        font.weight: Font.Bold
                                                        elide: Text.ElideRight
                                                    }

                                                    UiControls.NetBadge {
                                                        text: peerRow.isSelf
                                                            ? "本机"
                                                            : (peerRow.isPublicServer
                                                                ? "公共中继"
                                                                : (peerRow.relayRoute ? "中继" : "P2P"))
                                                        tone: peerRow.isSelf
                                                            ? "mesh"
                                                            : (peerRow.relayRoute ? "warning" : "success")
                                                        compact: true
                                                    }
                                                }

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 8

                                                    Text {
                                                        text: peerRow.ipv4.length > 0 ? peerRow.ipv4 : "无虚拟 IP"
                                                        color: theme.subtext
                                                        font.pixelSize: theme.fontSizeCaption
                                                    }

                                                    Text {
                                                        visible: Array.isArray(peerRow.proxyCidrs) && peerRow.proxyCidrs.length > 0
                                                        text: "· " + peerRow.proxyCidrs.length + " 子网"
                                                        color: theme.meshAccent
                                                        font.pixelSize: theme.fontSizeCaption
                                                        font.weight: Font.Bold
                                                    }

                                                    Item { Layout.fillWidth: true }
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.alignment: Qt.AlignVCenter
                                                spacing: 2

                                                Text {
                                                    Layout.alignment: Qt.AlignRight
                                                    text: peerRow.isSelf
                                                        ? "Local"
                                                        : (peerRow.latencyText.length > 0 ? peerRow.latencyText : "--")
                                                    color: peerRow.isSelf ? theme.meshAccent : meshRoot.latencyColor(peerRow.latencyMs)
                                                    font.pixelSize: theme.fontSizeSmall
                                                    font.weight: Font.Bold
                                                }

                                                Text {
                                                    Layout.alignment: Qt.AlignRight
                                                    text: peerRow.tunnelProto.length > 0 ? peerRow.tunnelProto.toUpperCase() : (peerRow.natType || "")
                                                    color: theme.faint
                                                    font.pixelSize: theme.fontSizeCaption
                                                }
                                            }
                                        }

                                        MouseArea {
                                            id: peerRowMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                meshRoot.selectedPeerKey = peerRow.rowKey
                                                meshRoot.selectedPeerObj = controller.peerModel.get(peerRow.index)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Right 38%: Persistent Node Detail Card
                    UiControls.NetCard {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: meshRoot.width >= 760 ? 38 : 1
                        elevated: true
                        customRadius: 20

                        ScrollView {
                            id: detailScroll
                            anchors.fill: parent
                            anchors.margins: 16
                            contentWidth: availableWidth
                            clip: true
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                            ColumnLayout {
                                width: detailScroll.availableWidth
                                spacing: 14

                                // Empty Detail Placeholder
                                ColumnLayout {
                                    visible: !meshRoot.selectedPeerObj
                                    Layout.fillWidth: true
                                    Layout.topMargin: 48
                                    spacing: 8

                                    NetIcon {
                                        Layout.alignment: Qt.AlignHCenter
                                        name: "info"
                                        size: 26
                                        color: theme.faint
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "选择左侧节点查看详情"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeSmall
                                    }
                                }

                                // Detail Body
                                ColumnLayout {
                                    id: detailBody
                                    visible: Boolean(meshRoot.selectedPeerObj)
                                    Layout.fillWidth: true
                                    spacing: 14

                                    readonly property var p: meshRoot.selectedPeerObj || ({})
                                    readonly property bool pSelf: Boolean(p.isSelf)
                                    readonly property bool pRelay: meshRoot.isRelayRoute(p.routeType)
                                    readonly property var pCidrs: Array.isArray(p.proxyCidrs) ? p.proxyCidrs : []

                                    // Header: Hostname + Badge
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            text: String(detailBody.p.hostname || ("Peer #" + String(detailBody.p.peerId || "")))
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSection
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }

                                        UiControls.NetBadge {
                                            text: detailBody.pSelf
                                                ? "本机节点"
                                                : (detailBody.pRelay ? "中继转发" : "P2P 直连")
                                            tone: detailBody.pSelf
                                                ? "mesh"
                                                : (detailBody.pRelay ? "warning" : "success")
                                            showDot: true
                                        }
                                    }

                                    // Virtual IP Copy Strip
                                    UiControls.NetCard {
                                        Layout.fillWidth: true
                                        blockTone: true
                                        customRadius: 12
                                        implicitHeight: 42

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 8
                                            spacing: 8

                                            Text {
                                                text: "虚拟 IP"
                                                color: theme.subtext
                                                font.pixelSize: theme.fontSizeCaption
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: String(detailBody.p.ipv4 || "未分配")
                                                color: theme.text
                                                font.pixelSize: theme.fontSizeBody
                                                font.weight: Font.Bold
                                                elide: Text.ElideRight
                                            }

                                            UiControls.NetIconButton {
                                                iconName: "copy"
                                                compact: true
                                                iconSize: 14
                                                tooltip: "复制虚拟 IP"
                                                enabled: String(detailBody.p.ipv4 || "").length > 0
                                                onClicked: controller.copyText(String(detailBody.p.ipv4 || ""))
                                            }
                                        }
                                    }

                                    // 2x2 Metrics Grid
                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 2
                                        columnSpacing: 8
                                        rowSpacing: 8

                                        UiControls.NetCard {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            blockTone: true
                                            customRadius: 12
                                            implicitHeight: 54
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 10
                                                spacing: 2
                                                Text { text: "延迟"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                                Text {
                                                    text: detailBody.pSelf
                                                        ? "0 ms"
                                                        : String(detailBody.p.latencyText || "--")
                                                    color: detailBody.pSelf
                                                        ? theme.meshAccent
                                                        : meshRoot.latencyColor(detailBody.p.latencyMs)
                                                    font.pixelSize: theme.fontSizeBody
                                                    font.weight: Font.Bold
                                                }
                                            }
                                        }

                                        UiControls.NetCard {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            blockTone: true
                                            customRadius: 12
                                            implicitHeight: 54
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 10
                                                spacing: 2
                                                Text { text: "丢包率"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                                Text {
                                                    text: String(detailBody.p.lossRateText || "--")
                                                    color: theme.text
                                                    font.pixelSize: theme.fontSizeBody
                                                    font.weight: Font.Bold
                                                }
                                            }
                                        }

                                        UiControls.NetCard {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            blockTone: true
                                            customRadius: 12
                                            implicitHeight: 54
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 10
                                                spacing: 2
                                                Text { text: "NAT 类型"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: String(detailBody.p.natType || "未知")
                                                    color: theme.text
                                                    font.pixelSize: theme.fontSizeSmall
                                                    font.weight: Font.Bold
                                                    elide: Text.ElideRight
                                                }
                                            }
                                        }

                                        UiControls.NetCard {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            blockTone: true
                                            customRadius: 12
                                            implicitHeight: 54
                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: 10
                                                spacing: 2
                                                Text { text: "传输协议"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: String(detailBody.p.tunnelProto || "--").toUpperCase()
                                                    color: theme.text
                                                    font.pixelSize: theme.fontSizeSmall
                                                    font.weight: Font.Bold
                                                    elide: Text.ElideRight
                                                }
                                            }
                                        }
                                    }

                                    // Traffic & Version Meta
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Text {
                                            Layout.fillWidth: true
                                            text: "↑ " + String(detailBody.p.txText || "0 B")
                                                + "   ↓ " + String(detailBody.p.rxText || "0 B")
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                        Text {
                                            visible: String(detailBody.p.version || "").length > 0
                                            text: "v" + String(detailBody.p.version || "")
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        color: theme.hairline
                                    }

                                    // Exported Subnet Proxy CIDRs + Auto-Excluded Badge
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            NetIcon { name: "subnet"; size: 15; color: theme.meshAccent }

                                            Text {
                                                Layout.fillWidth: true
                                                text: "宣告子网路由"
                                                color: theme.text
                                                font.pixelSize: theme.fontSizeSmall
                                                font.weight: Font.Bold
                                            }

                                            UiControls.NetBadge {
                                                visible: controller.autoSyncMeshRoutes
                                                text: "防冲突同步中"
                                                tone: "mesh"
                                                compact: true
                                            }
                                        }

                                        Text {
                                            visible: detailBody.pCidrs.length === 0
                                            text: "该节点未宣告子网代理网段"
                                            color: theme.faint
                                            font.pixelSize: theme.fontSizeCaption
                                        }

                                        Repeater {
                                            model: detailBody.pCidrs
                                            delegate: Rectangle {
                                                required property var modelData
                                                readonly property string cidrStr: String(modelData || "")
                                                readonly property bool excluded: meshRoot.isCidrAutoExcluded(cidrStr)

                                                Layout.fillWidth: true
                                                implicitHeight: 34
                                                radius: theme.rounded ? 10 : 0
                                                color: theme.cardSurface

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 10
                                                    anchors.rightMargin: 8
                                                    spacing: 6

                                                    Text {
                                                        Layout.fillWidth: true
                                                        text: cidrStr
                                                        color: theme.text
                                                        font.pixelSize: theme.fontSizeSmall
                                                        elide: Text.ElideRight
                                                    }

                                                    UiControls.NetBadge {
                                                        visible: excluded
                                                        text: "已免代理 ✓"
                                                        tone: "mesh"
                                                        compact: true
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

            // =================================================================
            // SUBTAB 1: 配置 (Full Structured Form + 20 Flags)
            // =================================================================
            ScrollView {
                id: formScroll
                visible: meshRoot.activeSubtab === 1
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                Item {
                    width: formScroll.availableWidth
                    implicitHeight: formCol.implicitHeight + 24

                    ColumnLayout {
                        id: formCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 22
                        anchors.rightMargin: 22
                        anchors.topMargin: 4
                        spacing: 14

                        // Validation Feedback Strip
                        Rectangle {
                            visible: meshRoot.validationMsg.length > 0
                            Layout.fillWidth: true
                            implicitHeight: valTxt.implicitHeight + 16
                            radius: theme.rounded ? 12 : 0
                            color: meshRoot.validationOk
                                ? theme.withAlpha(theme.delayGood, theme.dark ? 0.18 : 0.12)
                                : theme.withAlpha(theme.delayBad, theme.dark ? 0.20 : 0.12)

                            Text {
                                id: valTxt
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                text: meshRoot.validationMsg
                                color: meshRoot.validationOk ? theme.delayGood : theme.delayBad
                                font.pixelSize: theme.fontSizeSmall
                                wrapMode: Text.WordWrap
                            }
                        }

                        // Raw TOML Mode Notice
                        UiControls.NetCard {
                            visible: meshRoot.dRawTomlMode
                            Layout.fillWidth: true
                            blockTone: true
                            customRadius: 14
                            implicitHeight: rawNoticeRow.implicitHeight + 18

                            RowLayout {
                                id: rawNoticeRow
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 10

                                NetIcon { name: "code"; size: 16; color: theme.meshAccent }

                                Text {
                                    Layout.fillWidth: true
                                    text: "当前以原始 TOML 运行，保存表单将切换回表单生成模式"
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeSmall
                                    elide: Text.ElideRight
                                }

                                UiControls.NetButton {
                                    compact: true
                                    tonalStyle: true
                                    pill: true
                                    text: "编辑 TOML"
                                    onClicked: controller.meshSubtab = 2
                                }
                            }
                        }

                        // Card 1: Basic Identity & IPv4
                        UiControls.NetCard {
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: basicCol.implicitHeight + 32

                            ColumnLayout {
                                id: basicCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 16
                                spacing: 14

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    Text {
                                        text: "基础组网"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSection
                                        font.weight: Font.Bold
                                    }

                                    Item { Layout.fillWidth: true }

                                    UiControls.NetSegmentedBar {
                                        Layout.preferredWidth: 280
                                        compact: true
                                        items: meshRoot.methodLabels
                                        currentIndex: meshRoot.currentMethodIndex
                                        activeColor: theme.meshAccent
                                        activeTextColor: theme.meshAccentText
                                        onActivated: (idx) => {
                                            const n = Number(idx)
                                            if (n >= 0 && n < meshRoot.methodValues.length) {
                                                meshRoot.dNetworkingMethod = meshRoot.methodValues[n]
                                                meshRoot.markDirty()
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 4
                                        Text { text: "实例名称"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        UiControls.NetTextField {
                                            id: instanceNameField
                                            Layout.fillWidth: true
                                            placeholderText: "default"
                                            onTextEdited: meshRoot.markDirty()
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 4
                                        Text { text: "节点主机名"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        UiControls.NetTextField {
                                            id: hostnameField
                                            Layout.fillWidth: true
                                            placeholderText: "留空使用系统主机名"
                                            onTextEdited: meshRoot.markDirty()
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    Text {
                                        Layout.fillWidth: true
                                        text: "身份认证"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                    }

                                    MeshFlagSwitch {
                                        text: "使用凭据文件"
                                        switchValue: meshRoot.dUseCredentialMode
                                        onSwitchToggled: (v) => {
                                            meshRoot.dUseCredentialMode = v
                                            meshRoot.markDirty()
                                        }
                                    }
                                }

                                RowLayout {
                                    visible: !meshRoot.dUseCredentialMode
                                    Layout.fillWidth: true
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 4
                                        Text { text: "网络名称"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        UiControls.NetTextField {
                                            id: networkNameField
                                            Layout.fillWidth: true
                                            placeholderText: "easytier"
                                            onTextEdited: meshRoot.markDirty()
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 4
                                        Text { text: "网络密钥"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            UiControls.NetTextField {
                                                id: networkSecretField
                                                Layout.fillWidth: true
                                                echoMode: meshRoot.showSecret ? TextInput.Normal : TextInput.Password
                                                placeholderText: "输入共享密钥"
                                                onTextEdited: meshRoot.markDirty()
                                            }
                                            UiControls.NetButton {
                                                compact: true
                                                subtleStyle: true
                                                pill: true
                                                text: meshRoot.showSecret ? "隐藏" : "显示"
                                                onClicked: meshRoot.showSecret = !meshRoot.showSecret
                                            }
                                        }
                                    }
                                }

                                ColumnLayout {
                                    visible: meshRoot.dUseCredentialMode
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Text { text: "凭据文件路径"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                    UiControls.NetTextField {
                                        id: credentialFileField
                                        Layout.fillWidth: true
                                        monoFont: true
                                        placeholderText: "C:\\path\\to\\credential.et"
                                        onTextEdited: meshRoot.markDirty()
                                    }
                                }

                                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    Text {
                                        Layout.fillWidth: true
                                        text: "虚拟 IPv4 地址（DHCP 自动分配）"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeBody
                                    }
                                    MeshFlagSwitch {
                                        switchValue: meshRoot.dDhcp
                                        onSwitchToggled: (v) => {
                                            meshRoot.dDhcp = v
                                            meshRoot.markDirty()
                                        }
                                    }
                                }

                                RowLayout {
                                    visible: !meshRoot.dDhcp
                                    Layout.fillWidth: true
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 3
                                        spacing: 4
                                        Text { text: "静态虚拟 IPv4"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        UiControls.NetTextField {
                                            id: ipv4Field
                                            Layout.fillWidth: true
                                            monoFont: true
                                            placeholderText: "10.126.126.1"
                                            onTextEdited: meshRoot.markDirty()
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        spacing: 4
                                        Text { text: "前缀长度"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        UiControls.NetTextField {
                                            id: networkLengthField
                                            Layout.fillWidth: true
                                            monoFont: true
                                            placeholderText: "24"
                                            onTextEdited: meshRoot.markDirty()
                                        }
                                    }
                                }
                            }
                        }

                        // Card 2: Connection Targets
                        UiControls.NetCard {
                            visible: meshRoot.dNetworkingMethod !== "standalone"
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: connCol.implicitHeight + 32

                            ColumnLayout {
                                id: connCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 16
                                spacing: 12

                                ColumnLayout {
                                    visible: meshRoot.dNetworkingMethod === "public"
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        text: "公共服务器地址"
                                        color: theme.text
                                        font.pixelSize: theme.fontSizeSection
                                        font.weight: Font.Bold
                                    }

                                    UiControls.NetTextField {
                                        id: publicServerField
                                        Layout.fillWidth: true
                                        monoFont: true
                                        placeholderText: "tcp://public.easytier.cn:11010"
                                        onTextEdited: meshRoot.markDirty()
                                    }

                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        UiControls.NetButton {
                                            compact: true
                                            subtleStyle: true
                                            pill: true
                                            text: "tcp://public.easytier.cn:11010"
                                            onClicked: {
                                                publicServerField.text = "tcp://public.easytier.cn:11010"
                                                meshRoot.markDirty()
                                            }
                                        }

                                        UiControls.NetButton {
                                            compact: true
                                            subtleStyle: true
                                            pill: true
                                            text: "wss://public.easytier.cn:11012"
                                            onClicked: {
                                                publicServerField.text = "wss://public.easytier.cn:11012"
                                                meshRoot.markDirty()
                                            }
                                        }
                                    }
                                }

                                UiControls.NetStringListEditor {
                                    visible: meshRoot.dNetworkingMethod === "manual"
                                    Layout.fillWidth: true
                                    title: "对端节点地址 (Peers)"
                                    items: meshRoot.dPeerUrls
                                    placeholder: "tcp://1.2.3.4:11010"
                                    addLabel: "添加节点"
                                    emptyHint: "暂无对端节点"
                                    presets: ["tcp://public.easytier.cn:11010", "udp://public.easytier.cn:11010"]
                                    onListEdited: (next) => {
                                        meshRoot.dPeerUrls = next
                                        meshRoot.markDirty()
                                    }
                                }
                            }
                        }

                        // Card 3: Collapsible Advanced Settings & All 20 Flags
                        UiControls.NetCard {
                            Layout.fillWidth: true
                            elevated: true
                            customRadius: 20
                            implicitHeight: advOuterCol.implicitHeight + 28

                            ColumnLayout {
                                id: advOuterCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 14

                                Item {
                                    Layout.fillWidth: true
                                    implicitHeight: 34

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        anchors.rightMargin: 4
                                        spacing: 8

                                        NetIcon { name: "config"; size: 16; color: theme.meshAccent }

                                        Text {
                                            Layout.fillWidth: true
                                            text: "高级组网参数与 Flags"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSection
                                            font.weight: Font.Bold
                                        }

                                        UiControls.NetBadge {
                                            text: "子网 · 转发 · 20 Flags"
                                            tone: "neutral"
                                            compact: true
                                        }

                                        NetIcon {
                                            name: meshRoot.advancedExpanded ? "chevron_down" : "chevron_right"
                                            size: 15
                                            color: theme.subtext
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: meshRoot.advancedExpanded = !meshRoot.advancedExpanded
                                    }
                                }

                                ColumnLayout {
                                    visible: meshRoot.advancedExpanded
                                    Layout.fillWidth: true
                                    spacing: 16

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    UiControls.NetStringListEditor {
                                        Layout.fillWidth: true
                                        title: "本地监听地址 (Listeners)"
                                        items: meshRoot.dListenerUrls
                                        placeholder: "tcp://0.0.0.0:11010"
                                        addLabel: "添加监听"
                                        emptyHint: "默认不额外监听"
                                        presets: ["tcp://0.0.0.0:11010", "udp://0.0.0.0:11010", "wg://0.0.0.0:11011"]
                                        onListEdited: (next) => {
                                            meshRoot.dListenerUrls = next
                                            meshRoot.markDirty()
                                        }
                                    }

                                    UiControls.NetStringListEditor {
                                        Layout.fillWidth: true
                                        title: "公网映射地址 (Mapped Listeners)"
                                        items: meshRoot.dMappedListeners
                                        placeholder: "tcp://your.domain.com:11010"
                                        addLabel: "添加映射"
                                        emptyHint: "未配置映射地址"
                                        onListEdited: (next) => {
                                            meshRoot.dMappedListeners = next
                                            meshRoot.markDirty()
                                        }
                                    }

                                    UiControls.NetStringListEditor {
                                        Layout.fillWidth: true
                                        title: "子网代理 CIDR (Proxy Networks · 开启防冲突后自动注入 Mihomo 排除)"
                                        items: meshRoot.dProxyCidrs
                                        placeholder: "192.168.10.0/24"
                                        addLabel: "添加网段"
                                        emptyHint: "未配置子网代理"
                                        presets: ["192.168.10.0/24", "192.168.6.0/24"]
                                        onListEdited: (next) => {
                                            meshRoot.dProxyCidrs = next
                                            meshRoot.markDirty()
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text {
                                            Layout.fillWidth: true
                                            text: "手动子网路由 (Manual Routes)"
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeBody
                                        }
                                        MeshFlagSwitch {
                                            switchValue: meshRoot.dEnableManualRoutes
                                            onSwitchToggled: (v) => {
                                                meshRoot.dEnableManualRoutes = v
                                                meshRoot.markDirty()
                                            }
                                        }
                                    }

                                    UiControls.NetStringListEditor {
                                        visible: meshRoot.dEnableManualRoutes
                                        Layout.fillWidth: true
                                        items: meshRoot.dRoutes
                                        placeholder: "192.168.100.0/24"
                                        addLabel: "添加路由"
                                        emptyHint: "未配置手动路由"
                                        onListEdited: (next) => {
                                            meshRoot.dRoutes = next
                                            meshRoot.markDirty()
                                        }
                                    }

                                    UiControls.NetStringListEditor {
                                        Layout.fillWidth: true
                                        title: "出口节点虚拟 IP (Exit Nodes)"
                                        items: meshRoot.dExitNodes
                                        placeholder: "10.126.126.1"
                                        addLabel: "添加出口"
                                        emptyHint: "未指定出口节点"
                                        onListEdited: (next) => {
                                            meshRoot.dExitNodes = next
                                            meshRoot.markDirty()
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 12

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            spacing: 6

                                            MeshFlagSwitch {
                                                text: "启用 SOCKS5 代理"
                                                switchValue: meshRoot.dEnableSocks5
                                                onSwitchToggled: (v) => {
                                                    meshRoot.dEnableSocks5 = v
                                                    meshRoot.markDirty()
                                                }
                                            }

                                            UiControls.NetTextField {
                                                id: socks5Field
                                                Layout.fillWidth: true
                                                enabled: meshRoot.dEnableSocks5
                                                monoFont: true
                                                placeholderText: "socks5://0.0.0.0:1080"
                                                onTextEdited: meshRoot.markDirty()
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            spacing: 6

                                            Text {
                                                text: "虚拟网卡名称 (dev_name)"
                                                color: theme.subtext
                                                font.pixelSize: theme.fontSizeSmall
                                                font.weight: Font.Bold
                                            }

                                            UiControls.NetTextField {
                                                id: devNameField
                                                Layout.fillWidth: true
                                                monoFont: true
                                                placeholderText: "留空自动分配"
                                                onTextEdited: meshRoot.markDirty()
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 10

                                            MeshFlagSwitch {
                                                text: "启用 WireGuard VPN Portal"
                                                switchValue: meshRoot.dEnableVpnPortal
                                                onSwitchToggled: (v) => {
                                                    meshRoot.dEnableVpnPortal = v
                                                    meshRoot.markDirty()
                                                }
                                            }

                                            Item { Layout.fillWidth: true }

                                            UiControls.NetButton {
                                                visible: meshRoot.dEnableVpnPortal
                                                compact: true
                                                tonalStyle: true
                                                iconName: "vpn"
                                                text: "查看客户端配置"
                                                onClicked: meshRoot.openVpnPortalEntry()
                                            }
                                        }

                                        RowLayout {
                                            visible: meshRoot.dEnableVpnPortal
                                            Layout.fillWidth: true
                                            spacing: 12

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                spacing: 4
                                                Text { text: "服务端监听地址"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                                UiControls.NetTextField {
                                                    id: vpnListenField
                                                    Layout.fillWidth: true
                                                    monoFont: true
                                                    placeholderText: "0.0.0.0:22022"
                                                    onTextEdited: meshRoot.markDirty()
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                spacing: 4
                                                Text { text: "客户端虚拟网段"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                                UiControls.NetTextField {
                                                    id: vpnClientNetField
                                                    Layout.fillWidth: true
                                                    monoFont: true
                                                    placeholderText: "10.14.14.2/24"
                                                    onTextEdited: meshRoot.markDirty()
                                                }
                                            }
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    // Port Forwards
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Text {
                                            text: "端口转发 (Port Forwards)"
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeSmall
                                            font.weight: Font.Bold
                                        }

                                        Repeater {
                                            model: Array.isArray(meshRoot.dPortForwards) ? meshRoot.dPortForwards : []
                                            delegate: Rectangle {
                                                required property var modelData
                                                required property int index
                                                Layout.fillWidth: true
                                                implicitHeight: 38
                                                radius: theme.rounded ? 10 : 0
                                                color: theme.cardSurface

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 10
                                                    anchors.rightMargin: 6
                                                    spacing: 8

                                                    UiControls.NetBadge {
                                                        text: String(modelData.proto || "tcp").toUpperCase()
                                                        tone: "mesh"
                                                        compact: true
                                                    }

                                                    Text {
                                                        Layout.fillWidth: true
                                                        text: String(modelData.bindAddr || "") + "  →  " + String(modelData.dstAddr || "")
                                                        color: theme.text
                                                        font.pixelSize: theme.fontSizeSmall
                                                        elide: Text.ElideMiddle
                                                    }

                                                    UiControls.NetIconButton {
                                                        iconName: "trash"
                                                        iconSize: 14
                                                        compact: true
                                                        dangerStyle: true
                                                        tooltip: "删除"
                                                        onClicked: meshRoot.removePortForward(index)
                                                    }
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            UiControls.NetComboBox {
                                                id: pfProtoCombo
                                                Layout.preferredWidth: 84
                                                model: ["tcp", "udp"]
                                                optionLabels: ["TCP", "UDP"]
                                            }

                                            UiControls.NetTextField {
                                                id: pfBindField
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                monoFont: true
                                                placeholderText: "本地监听 0.0.0.0:8080"
                                            }

                                            UiControls.NetTextField {
                                                id: pfDstField
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 1
                                                monoFont: true
                                                placeholderText: "目标 10.126.126.2:80"
                                            }

                                            UiControls.NetButton {
                                                tonalStyle: true
                                                pill: true
                                                text: "添加"
                                                enabled: pfBindField.text.trim().length > 0 && pfDstField.text.trim().length > 0
                                                onClicked: meshRoot.addPortForward()
                                            }
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    // Transport & Encryption
                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 2
                                        columnSpacing: 12
                                        rowSpacing: 10

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "MTU"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetTextField {
                                                id: mtuField
                                                Layout.fillWidth: true
                                                monoFont: true
                                                placeholderText: "1380"
                                                onTextEdited: meshRoot.markDirty()
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "默认传输协议"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetComboBox {
                                                id: defaultProtoCombo
                                                Layout.fillWidth: true
                                                model: meshRoot.protocolOptions
                                                onActivated: meshRoot.markDirty()
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "加密算法"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetComboBox {
                                                id: encAlgoCombo
                                                Layout.fillWidth: true
                                                model: meshRoot.encryptionOptions
                                                onActivated: meshRoot.markDirty()
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4
                                            Text { text: "数据压缩"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                            UiControls.NetComboBox {
                                                id: compressCombo
                                                Layout.fillWidth: true
                                                model: meshRoot.compressOptions
                                                optionLabels: meshRoot.compressLabels
                                                onActivated: meshRoot.markDirty()
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 4
                                        Text { text: "中继网络白名单 (relay_network_whitelist)"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                                        UiControls.NetTextField {
                                            id: relayWhitelistField
                                            Layout.fillWidth: true
                                            monoFont: true
                                            placeholderText: "*"
                                            onTextEdited: meshRoot.markDirty()
                                        }
                                    }

                                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: theme.hairline }

                                    // All 20 Core Boolean Flags
                                    Text {
                                        text: "内核 Flags（20 项）"
                                        color: theme.subtext
                                        font.pixelSize: theme.fontSizeSmall
                                        font.weight: Font.Bold
                                    }

                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: meshRoot.width >= 720 ? 2 : 1
                                        columnSpacing: 16
                                        rowSpacing: 8

                                        MeshFlagCheck { Layout.fillWidth: true; text: "启用传输加密 (enable_encryption)"; flagValue: meshRoot.dEnableEncryption; onFlagToggled: (v) => { meshRoot.dEnableEncryption = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "启用 IPv6 (enable_ipv6)"; flagValue: meshRoot.dEnableIpv6; onFlagToggled: (v) => { meshRoot.dEnableIpv6 = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "低延迟优先 (latency_first)"; flagValue: meshRoot.dLatencyFirst; onFlagToggled: (v) => { meshRoot.dLatencyFirst = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "作为出口节点 (enable_exit_node)"; flagValue: meshRoot.dEnableExitNode; onFlagToggled: (v) => { meshRoot.dEnableExitNode = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "无 TUN 模式 (no_tun)"; flagValue: meshRoot.dNoTun; onFlagToggled: (v) => { meshRoot.dNoTun = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "用户态协议栈 (use_smoltcp)"; flagValue: meshRoot.dUseSmoltcp; onFlagToggled: (v) => { meshRoot.dUseSmoltcp = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "禁用 P2P 直连 (disable_p2p)"; flagValue: meshRoot.dDisableP2p; onFlagToggled: (v) => { meshRoot.dDisableP2p = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "仅允许 P2P (p2p_only)"; flagValue: meshRoot.dP2pOnly; onFlagToggled: (v) => { meshRoot.dP2pOnly = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "中继全部 Peer RPC (relay_all_peer_rpc)"; flagValue: meshRoot.dRelayAllPeerRpc; onFlagToggled: (v) => { meshRoot.dRelayAllPeerRpc = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "禁用 UDP 打洞 (disable_udp_hole_punching)"; flagValue: meshRoot.dDisableUdpHolePunching; onFlagToggled: (v) => { meshRoot.dDisableUdpHolePunching = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "禁用 TCP 打洞 (disable_tcp_hole_punching)"; flagValue: meshRoot.dDisableTcpHolePunching; onFlagToggled: (v) => { meshRoot.dDisableTcpHolePunching = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "禁用对称 NAT 打洞 (disable_sym_hole_punching)"; flagValue: meshRoot.dDisableSymHolePunching; onFlagToggled: (v) => { meshRoot.dDisableSymHolePunching = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "多线程引擎 (multi_thread)"; flagValue: meshRoot.dMultiThread; onFlagToggled: (v) => { meshRoot.dMultiThread = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "绑定物理网卡 (bind_device)"; flagValue: meshRoot.dBindDevice; onFlagToggled: (v) => { meshRoot.dBindDevice = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "启用 KCP 代理 (enable_kcp_proxy)"; flagValue: meshRoot.dEnableKcpProxy; onFlagToggled: (v) => { meshRoot.dEnableKcpProxy = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "启用 QUIC 代理 (enable_quic_proxy)"; flagValue: meshRoot.dEnableQuicProxy; onFlagToggled: (v) => { meshRoot.dEnableQuicProxy = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "启用魔法 DNS (accept_dns)"; flagValue: meshRoot.dAcceptDns; onFlagToggled: (v) => { meshRoot.dAcceptDns = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "私有网络模式 (private_mode)"; flagValue: meshRoot.dPrivateMode; onFlagToggled: (v) => { meshRoot.dPrivateMode = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "系统内核转发子网代理 (proxy_forward_by_system)"; flagValue: meshRoot.dProxyForwardBySystem; onFlagToggled: (v) => { meshRoot.dProxyForwardBySystem = v; meshRoot.markDirty() } }
                                        MeshFlagCheck { Layout.fillWidth: true; text: "启用 UDP FEC 抗丢包 (enable_udp_fec)"; flagValue: meshRoot.dEnableUdpFec; onFlagToggled: (v) => { meshRoot.dEnableUdpFec = v; meshRoot.markDirty() } }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // =================================================================
            // SUBTAB 2: TOML (Bidirectional Raw Editor)
            // =================================================================
            ColumnLayout {
                visible: meshRoot.activeSubtab === 2
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.topMargin: 4
                anchors.bottomMargin: 18
                spacing: 12

                UiControls.NetCard {
                    Layout.fillWidth: true
                    elevated: true
                    customRadius: 18
                    implicitHeight: tomlBarFlow.implicitHeight + 24

                    Flow {
                        id: tomlBarFlow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 8

                        MeshFlagSwitch {
                            text: "保留原始 TOML"
                            switchValue: meshRoot.rawModeEnabled
                            onSwitchToggled: (v) => {
                                meshRoot.rawModeEnabled = v
                                meshRoot.tomlDirty = true
                            }
                        }

                        UiControls.NetButton {
                            compact: true
                            pill: true
                            tonalStyle: true
                            text: "从表单生成"
                            onClicked: meshRoot.regenerateFromForm()
                        }

                        UiControls.NetButton {
                            compact: true
                            pill: true
                            tonalStyle: true
                            text: "同步到表单"
                            enabled: !controller.busy
                            onClicked: meshRoot.applyTomlToForm()
                        }

                        UiControls.NetButton {
                            compact: true
                            pill: true
                            subtleStyle: true
                            text: "导入文件"
                            enabled: !controller.busy
                            onClicked: controller.importTomlFile()
                        }

                        UiControls.NetButton {
                            compact: true
                            pill: true
                            subtleStyle: true
                            text: "粘贴导入"
                            enabled: !controller.busy
                            onClicked: {
                                pasteTomlArea.text = ""
                                importTextPopup.open()
                            }
                        }

                        UiControls.NetButton {
                            compact: true
                            pill: true
                            subtleStyle: true
                            text: "导出"
                            onClicked: controller.exportTomlFile(tomlArea.text, meshRoot.suggestedExportName())
                        }

                        UiControls.NetButton {
                            compact: true
                            pill: true
                            subtleStyle: true
                            iconName: "copy"
                            text: "复制"
                            onClicked: controller.copyText(tomlArea.text)
                        }
                    }
                }

                Rectangle {
                    visible: meshRoot.tomlValidationText.length > 0
                    Layout.fillWidth: true
                    implicitHeight: tomlValTxt.implicitHeight + 14
                    radius: theme.rounded ? 10 : 0
                    color: meshRoot.tomlValidOk
                        ? theme.withAlpha(theme.delayGood, theme.dark ? 0.18 : 0.12)
                        : theme.withAlpha(theme.delayBad, theme.dark ? 0.20 : 0.12)

                    Text {
                        id: tomlValTxt
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        text: meshRoot.tomlValidationText
                        color: meshRoot.tomlValidOk ? theme.delayGood : theme.delayBad
                        font.pixelSize: theme.fontSizeSmall
                        wrapMode: Text.WordWrap
                    }
                }

                UiControls.NetTextArea {
                    id: tomlArea
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    monospace: true
                    placeholderText: "# EasyTier TOML 配置"
                    onTextChanged: {
                        if (!meshRoot.loadingToml) {
                            meshRoot.tomlDirty = true
                            liveValidateTimer.restart()
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Multi-Instance Dropdown Menu Popup
    // =========================================================================
    Popup {
        id: instanceMenu
        width: 296
        padding: 8
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            radius: theme.rounded ? 16 : 0
            color: theme.surface
            border.width: 1
            border.color: theme.hairline
        }

        contentItem: ColumnLayout {
            spacing: 4

            Repeater {
                model: controller.networkModel
                delegate: Rectangle {
                    id: instRow
                    required property string instanceId
                    required property string instanceName
                    required property string networkName
                    required property string virtualIp
                    required property bool running
                    required property bool isSelected

                    Layout.fillWidth: true
                    implicitHeight: 42
                    radius: theme.rounded ? 10 : 0
                    color: instRow.isSelected
                        ? theme.meshAccentSoft
                        : (instRowMouse.containsMouse ? theme.hover : "transparent")

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: 7
                            Layout.preferredHeight: 7
                            radius: 3.5
                            color: instRow.running ? theme.meshAccent : theme.faint
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                Layout.fillWidth: true
                                text: instRow.instanceName.length > 0
                                    ? instRow.instanceName
                                    : (instRow.networkName.length > 0 ? instRow.networkName : "未命名实例")
                                color: instRow.isSelected ? theme.meshAccent : theme.text
                                font.pixelSize: theme.fontSizeSmall
                                font.weight: instRow.isSelected ? Font.Bold : Font.Normal
                                elide: Text.ElideRight
                            }

                            Text {
                                visible: instRow.virtualIp.length > 0
                                Layout.fillWidth: true
                                text: instRow.virtualIp
                                color: theme.subtext
                                font.pixelSize: theme.fontSizeCaption
                                elide: Text.ElideRight
                            }
                        }

                        NetIcon {
                            visible: instRow.isSelected
                            name: "check"
                            size: 14
                            color: theme.meshAccent
                        }
                    }

                    MouseArea {
                        id: instRowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            controller.selectNetwork(instRow.instanceId)
                            instanceMenu.close()
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 2
                Layout.bottomMargin: 2
                Layout.preferredHeight: 1
                color: theme.hairline
            }

            // Batch Start / Stop Row
            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                UiControls.NetButton {
                    Layout.fillWidth: true
                    compact: true
                    tonalStyle: true
                    iconName: "play"
                    text: "全部启动"
                    enabled: !controller.busy && controller.meshTotalCount > 0
                    onClicked: {
                        instanceMenu.close()
                        controller.startAllNetworks()
                    }
                }

                UiControls.NetButton {
                    Layout.fillWidth: true
                    compact: true
                    subtleStyle: true
                    iconName: "pause"
                    text: "全部停止"
                    enabled: !controller.busy && controller.meshRunningCount > 0
                    onClicked: {
                        instanceMenu.close()
                        controller.stopAllNetworks()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 2
                Layout.bottomMargin: 2
                Layout.preferredHeight: 1
                color: theme.hairline
            }

            // WireGuard VPN Portal Entry inside Dropdown Menu
            Rectangle {
                visible: controller.selectedInstanceId.length > 0
                Layout.fillWidth: true
                implicitHeight: 34
                radius: theme.rounded ? 10 : 0
                color: portalMenuMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon { name: "vpn"; size: 15; color: theme.meshAccent }
                    Text { Layout.fillWidth: true; text: "WireGuard VPN Portal"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                }

                MouseArea {
                    id: portalMenuMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        instanceMenu.close()
                        meshRoot.openVpnPortalEntry()
                    }
                }
            }

            // Remote Config Shortcut (visible in remote hosting mode)
            Rectangle {
                visible: controller.remoteMode
                Layout.fillWidth: true
                implicitHeight: 34
                radius: theme.rounded ? 10 : 0
                color: remoteMenuMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon { name: "server"; size: 15; color: theme.meshAccent }
                    Text { Layout.fillWidth: true; text: "查看远程配置托管"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                }

                MouseArea {
                    id: remoteMenuMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        instanceMenu.close()
                        controller.openPage(5, "remote")
                    }
                }
            }

            // New Instance
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 34
                radius: theme.rounded ? 10 : 0
                color: newInstMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon { name: "plus"; size: 15; color: theme.meshAccent }
                    Text { Layout.fillWidth: true; text: "新建实例"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                }

                MouseArea {
                    id: newInstMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    enabled: !controller.busy
                    onClicked: {
                        instanceMenu.close()
                        controller.createNetwork()
                    }
                }
            }

            // Duplicate Instance
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 34
                radius: theme.rounded ? 10 : 0
                color: dupInstMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon { name: "duplicate"; size: 15; color: theme.subtext }
                    Text {
                        Layout.fillWidth: true
                        text: "复制副本"
                        color: controller.selectedInstanceId.length > 0 ? theme.text : theme.faint
                        font.pixelSize: theme.fontSizeSmall
                    }
                }

                MouseArea {
                    id: dupInstMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    enabled: !controller.busy && controller.selectedInstanceId.length > 0
                    onClicked: {
                        instanceMenu.close()
                        controller.duplicateNetwork(controller.selectedInstanceId)
                    }
                }
            }

            // Delete Instance
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 34
                radius: theme.rounded ? 10 : 0
                color: delInstMouse.containsMouse && delInstMouse.enabled
                    ? theme.withAlpha(theme.delayBad, 0.14)
                    : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon {
                        name: "trash"
                        size: 15
                        color: delInstMouse.enabled ? theme.delayBad : theme.faint
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "删除当前实例"
                        color: delInstMouse.enabled ? theme.delayBad : theme.faint
                        font.pixelSize: theme.fontSizeSmall
                    }
                }

                MouseArea {
                    id: delInstMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    enabled: !controller.busy && controller.selectedInstanceId.length > 0 && controller.meshTotalCount > 1
                    onClicked: {
                        instanceMenu.close()
                        meshRoot.requestDeleteCurrent()
                    }
                }
            }
        }
    }

    // =========================================================================
    // Paste TOML Text Import Popup
    // =========================================================================
    Popup {
        id: importTextPopup
        modal: true
        focus: true
        padding: 18
        anchors.centerIn: Overlay.overlay
        width: Math.max(320, Math.min(560, meshRoot.width - 48))
        height: Math.max(300, Math.min(440, meshRoot.height - 48))
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        property bool replaceSelectedVal: false

        onOpened: controller.setDialogOpen(true)
        onClosed: controller.setDialogOpen(false)

        Overlay.modal: Rectangle {
            color: theme.withAlpha("#000000", theme.dark ? 0.54 : 0.28)
        }

        background: Rectangle {
            radius: theme.rounded ? 20 : 0
            color: theme.surface
            border.width: 1
            border.color: theme.hairline
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: "粘贴导入 TOML"
                    color: theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                }
                UiControls.NetCloseButton {
                    onClicked: importTextPopup.close()
                }
            }

            UiControls.NetTextArea {
                id: pasteTomlArea
                Layout.fillWidth: true
                Layout.fillHeight: true
                monospace: true
                placeholderText: "粘贴完整的 EasyTier TOML 配置文本…"
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                MeshFlagSwitch {
                    text: "覆盖当前选中实例"
                    switchValue: importTextPopup.replaceSelectedVal
                    onSwitchToggled: (v) => { importTextPopup.replaceSelectedVal = v }
                }

                Item { Layout.fillWidth: true }

                UiControls.NetButton {
                    subtleStyle: true
                    pill: true
                    text: "取消"
                    onClicked: importTextPopup.close()
                }

                UiControls.NetButton {
                    meshStyle: true
                    pill: true
                    text: "导入"
                    enabled: pasteTomlArea.text.trim().length > 0 && !controller.busy
                    onClicked: {
                        if (controller.importTomlText(pasteTomlArea.text, importTextPopup.replaceSelectedVal)) {
                            importTextPopup.close()
                        }
                    }
                }
            }
        }
    }
}
