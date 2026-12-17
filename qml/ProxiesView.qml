import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: proxiesRoot

    property bool searchOpen: false
    property string searchKeyword: ""
    property bool hideTimeoutNodes: false
    property var filteredNodesCache: []

    readonly property bool isPreviewMode: controller.effectiveProxySource === "local_preview"
    readonly property bool hasApiErr: String(controller.proxyApiError || "").length > 0 || controller.proxyControlUnauthorized
    readonly property string apiErrorMessage: String(controller.proxyApiError || "").length > 0
        ? controller.proxyApiError
        : "旁路由密钥校验失败，请前往「工具 → 场景与旁路由」填写 Secret"
    readonly property bool isFiltering: searchKeyword.length > 0 || hideTimeoutNodes

    readonly property string titleDisplayText: {
        if (controller.effectiveProxySource === "gateway") {
            const lbl = String(controller.gatewaySourceLabel || "").trim()
            return lbl.length > 0 ? ("旁路由 · " + lbl) : "旁路由网关"
        }
        const localLbl = String(controller.localSourceLabel || "").trim()
        return localLbl.length > 0 ? ("本机订阅 · " + localLbl) : "本机订阅"
    }

    function focusSearch() {
        searchOpen = true
        searchField.forceActiveFocus()
    }

    function closeSearch() {
        searchOpen = false
        searchField.text = ""
        searchKeyword = ""
    }

    function toggleSearch() {
        if (searchOpen) closeSearch()
        else focusSearch()
    }

    function handleEscape() {
        if (sourcePopup.visible) { sourcePopup.close(); return }
        if (moreMenuPopup.visible) { moreMenuPopup.close(); return }
        if (allGroupsPopup.visible) { allGroupsPopup.close(); return }
        if (searchOpen) { closeSearch() }
    }

    function delayColorFor(level) {
        if (level === "good") return theme.delayGood
        if (level === "warn") return theme.delayWarn
        if (level === "bad") return theme.delayBad
        return theme.faint
    }

    function startLocalTunNow() {
        if (controller.proxyTier === "L1") {
            controller.setSceneOverride("proxy_only")
        } else if (!controller.proxyRunning) {
            controller.toggleProxy()
        } else {
            controller.setTunEnabled(true)
        }
    }

    function rebuildFilteredNodes() {
        if (!isFiltering) {
            filteredNodesCache = []
            return
        }
        const m = controller.proxyNodeModel
        if (!m) {
            filteredNodesCache = []
            return
        }
        const kw = searchKeyword
        const hideBad = hideTimeoutNodes
        const n = m.count
        const out = []
        for (let i = 0; i < n; ++i) {
            const idx = m.index(i, 0)
            const nm = String(m.data(idx, 257) || "")
            const tp = String(m.data(idx, 258) || "")
            const dm = Number(m.data(idx, 259))
            const dt = String(m.data(idx, 260) || "")
            const dl = String(m.data(idx, 261) || "none")
            const sel = Boolean(m.data(idx, 262))
            if (hideBad && (dm === 0 || dl === "bad")) continue
            if (kw.length > 0 && nm.toLowerCase().indexOf(kw) < 0 && tp.toLowerCase().indexOf(kw) < 0) continue
            out.push({ name: nm, type: tp, delayMs: dm, delayText: dt, delayLevel: dl, selected: sel })
        }
        filteredNodesCache = out
    }

    onSearchKeywordChanged: rebuildFilteredNodes()
    onHideTimeoutNodesChanged: rebuildFilteredNodes()

    Connections {
        target: controller
        function onProxiesChanged() {
            if (proxiesRoot.isFiltering) {
                proxiesRoot.rebuildFilteredNodes()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // 58px FlClash Header: Clickable Source Dropdown + [Search | Bolt] + More
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 58

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                spacing: 10

                // Native FlClash Title Dropdown Menu (0 extra vertical height, elides cleanly on 880px)
                Rectangle {
                    id: sourceTitleBtn
                    Layout.maximumWidth: Math.max(140, proxiesRoot.width - (proxiesRoot.searchOpen ? 410 : 180))
                    implicitWidth: Math.min(sourceTitleRow.implicitWidth + 14, Layout.maximumWidth)
                    implicitHeight: 36
                    radius: theme.rounded ? 10 : 0
                    color: sourceTitleMouse.containsMouse || sourcePopup.visible
                        ? theme.hover : "transparent"
                    Behavior on color { ColorAnimation { duration: 90 } }

                    Row {
                        id: sourceTitleRow
                        anchors.centerIn: parent
                        spacing: 6

                        Text {
                            width: Math.min(implicitWidth, Math.max(80, sourceTitleBtn.width - 36))
                            text: proxiesRoot.titleDisplayText
                            color: theme.text
                            font.pixelSize: theme.fontSizeTitle
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        NetIcon {
                            name: "chevron_down"
                            size: 16
                            color: theme.subtext
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: sourceTitleMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (sourcePopup.visible) sourcePopup.close()
                            else sourcePopup.open()
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Expandable Inline Search Box (240px, hidden by default)
                UiControls.NetTextField {
                    id: searchField
                    visible: proxiesRoot.searchOpen
                    Layout.preferredWidth: 240
                    implicitHeight: 34
                    placeholderText: "搜索节点或协议…"
                    onTextChanged: proxiesRoot.searchKeyword = text.trim().toLowerCase()
                    Keys.onEscapePressed: proxiesRoot.closeSearch()
                }

                // FlClash Dual Icon Pill Group: [Search | Delay Test]
                UiControls.NetIconPillGroup {
                    UiControls.NetIconButton {
                        iconName: "search"
                        iconSize: 16
                        buttonSize: 28
                        iconColor: theme.text
                        active: proxiesRoot.searchOpen
                        tooltipText: "搜索节点 (Ctrl+F)"
                        onClicked: proxiesRoot.toggleSearch()
                    }

                    UiControls.NetIconButton {
                        iconName: "bolt"
                        iconSize: 16
                        buttonSize: 28
                        iconColor: theme.text
                        tooltipText: "一键测速"
                        enabled: !controller.busy && controller.proxyInteractive && controller.selectedProxyGroup.length > 0
                        onClicked: controller.testCurrentGroupDelays(controller.selectedProxyGroup)
                    }
                }

                // Overflow Menu Button
                UiControls.NetIconButton {
                    id: moreBtn
                    iconName: "more"
                    iconSize: 17
                    tonal: true
                    iconColor: theme.text
                    tooltipText: "更多操作"
                    onClicked: {
                        if (moreMenuPopup.visible) moreMenuPopup.close()
                        else moreMenuPopup.open()
                    }
                }
            }
        }

        // =====================================================================
        // Conditional 32px Borderless Light Notice (0px when healthy)
        // =====================================================================
        Item {
            visible: proxiesRoot.hasApiErr || proxiesRoot.isPreviewMode
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 40 : 0

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                anchors.verticalCenter: parent.verticalCenter
                height: 32
                radius: theme.rounded ? 12 : 0
                color: proxiesRoot.hasApiErr
                    ? theme.withAlpha(theme.delayBad, theme.dark ? 0.16 : 0.10)
                    : theme.cardSurface

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: proxiesRoot.hasApiErr
                            ? proxiesRoot.apiErrorMessage
                            : "当前为订阅离线预览，启动本机代理后可实时测速与切换"
                        color: proxiesRoot.hasApiErr ? theme.delayBad : theme.subtext
                        font.pixelSize: theme.fontSizeCaption
                        elide: Text.ElideRight
                    }

                    UiControls.NetButton {
                        compact: true
                        subtleStyle: true
                        implicitHeight: 24
                        text: proxiesRoot.hasApiErr ? "去填密钥" : "启动本机代理"
                        enabled: !controller.busy
                        onClicked: {
                            if (proxiesRoot.hasApiErr) controller.openPage(5, "scene")
                            else proxiesRoot.startLocalTunNow()
                        }
                    }
                }
            }
        }

        // =====================================================================
        // Floating Group Tabs Strip (Directly on theme.page, no outer card)
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 46

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                spacing: 8

                ListView {
                    id: groupTabList
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    orientation: ListView.Horizontal
                    spacing: 8
                    clip: true
                    model: controller.proxyGroupModel

                    delegate: Rectangle {
                        id: groupPill
                        required property string name
                        readonly property bool isSel: name === controller.selectedProxyGroup
                        height: 36
                        width: Math.max(60, Math.ceil(pillLbl.implicitWidth) + 32)
                        radius: theme.rounded ? 18 : 0
                        color: isSel
                            ? theme.accentFill
                            : (pillMouse.containsMouse ? theme.insetSurface : theme.surface)
                        border.width: isSel ? 0 : 1
                        border.color: isSel ? "transparent" : theme.cardBorder
                        Behavior on color { ColorAnimation { duration: 100 } }

                        Text {
                            id: pillLbl
                            anchors.centerIn: parent
                            text: groupPill.name || ""
                            color: groupPill.isSel ? theme.accentText : theme.subtext
                            font.pixelSize: theme.fontSizeSmall
                            font.weight: groupPill.isSel ? Font.Bold : Font.Normal
                            elide: Text.ElideRight
                        }

                        MouseArea {
                            id: pillMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: controller.selectProxyGroup(groupPill.name)
                        }
                    }
                }

                UiControls.NetIconButton {
                    id: allGroupsBtn
                    visible: controller.proxyGroupModel.count > 0
                    iconName: "chevron_down"
                    iconSize: 16
                    tonal: true
                    iconColor: theme.subtext
                    tooltipText: "全部策略组"
                    onClicked: {
                        const pt = allGroupsBtn.mapToItem(proxiesRoot, 0, allGroupsBtn.height)
                        allGroupsPopup.x = Math.max(12, Math.floor(proxiesRoot.width - allGroupsPopup.width - 22))
                        allGroupsPopup.y = Math.floor(pt.y + 6)
                        allGroupsPopup.open()
                    }
                }
            }
        }

        // =====================================================================
        // Virtualized Responsive Node Grid (3-4 cols, 72px cards, 3 elements)
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            readonly property int displayedCount: proxiesRoot.isFiltering
                ? proxiesRoot.filteredNodesCache.length
                : controller.proxyNodeModel.count

            // Clean Empty State
            ColumnLayout {
                visible: parent.displayedCount === 0
                anchors.centerIn: parent
                width: Math.max(240, Math.min(parent.width - 48, 440))
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: proxiesRoot.hasApiErr
                        ? "无法加载旁路由节点"
                        : (proxiesRoot.isFiltering ? "无匹配节点" : "暂无可用节点")
                    color: proxiesRoot.hasApiErr ? theme.delayBad : theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: proxiesRoot.hasApiErr
                        ? proxiesRoot.apiErrorMessage
                        : (proxiesRoot.isFiltering
                            ? "尝试清空搜索词或关闭「仅看可用节点」"
                            : "可在「配置」页导入订阅，或点击左上标题切换旁路由网关")
                    color: theme.subtext
                    font.pixelSize: theme.fontSizeSmall
                }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 4
                    spacing: 8

                    UiControls.NetButton {
                        visible: proxiesRoot.hasApiErr
                        primaryStyle: true
                        text: "去填密钥"
                        onClicked: controller.openPage(5, "scene")
                    }

                    UiControls.NetButton {
                        visible: proxiesRoot.hasApiErr
                        tonalStyle: true
                        text: "查看本机订阅"
                        onClicked: controller.setProxySourceMode("local")
                    }

                    UiControls.NetButton {
                        visible: !proxiesRoot.hasApiErr && !proxiesRoot.isFiltering
                        primaryStyle: true
                        text: "前往配置"
                        onClicked: controller.openPage(3)
                    }

                    UiControls.NetButton {
                        visible: !proxiesRoot.hasApiErr && !proxiesRoot.isFiltering
                        tonalStyle: true
                        iconName: "refresh"
                        text: "刷新"
                        enabled: !controller.busy
                        onClicked: controller.refreshNow()
                    }

                    UiControls.NetButton {
                        visible: proxiesRoot.isFiltering
                        tonalStyle: true
                        text: "重置筛选"
                        onClicked: {
                            proxiesRoot.hideTimeoutNodes = false
                            proxiesRoot.closeSearch()
                        }
                    }
                }
            }

            GridView {
                id: nodeGrid
                visible: parent.displayedCount > 0
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 14
                anchors.topMargin: 6
                anchors.bottomMargin: 16
                clip: true
                reuseItems: true

                readonly property int availW: Math.max(400, Math.floor(width))
                readonly property int cols: Math.max(2, Math.min(4, Math.floor(availW / 235)))

                cellWidth: Math.floor(availW / cols)
                cellHeight: 80
                model: proxiesRoot.isFiltering ? proxiesRoot.filteredNodesCache : controller.proxyNodeModel
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                delegate: Item {
                    id: cellWrap
                    width: GridView.view ? GridView.view.cellWidth : 240
                    height: 80

                    readonly property var _row: proxiesRoot.isFiltering
                        ? (typeof modelData !== "undefined" && modelData ? modelData : null)
                        : (typeof model !== "undefined" && model ? model : null)
                    readonly property string nodeName: _row && _row.name !== undefined ? String(_row.name) : ""
                    readonly property string nodeType: _row && _row.type !== undefined ? String(_row.type) : "Proxy"
                    readonly property string nodeDelayText: _row && _row.delayText !== undefined ? String(_row.delayText) : ""
                    readonly property string nodeDelayLevel: _row && _row.delayLevel !== undefined ? String(_row.delayLevel) : "none"
                    readonly property bool nodeSelected: _row ? Boolean(_row.selected) : false

                    UiControls.NetCard {
                        anchors.fill: parent
                        anchors.rightMargin: 8
                        anchors.bottomMargin: 8
                        elevated: true
                        customRadius: 16
                        selected: cellWrap.nodeSelected
                        interactive: controller.proxyInteractive
                        hovered: cardMouse.containsMouse

                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: controller.proxyInteractive ? Qt.PointingHandCursor : Qt.ArrowCursor
                            enabled: controller.proxyInteractive && !controller.busy
                            onClicked: (mouse) => {
                                if (mouse.button === Qt.RightButton) {
                                    controller.testProxyNodeDelay(cellWrap.nodeName)
                                } else {
                                    controller.selectProxyNode(controller.selectedProxyGroup, cellWrap.nodeName)
                                }
                            }
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 13
                            anchors.rightMargin: 12
                            anchors.topMargin: 11
                            anchors.bottomMargin: 10
                            spacing: 6

                            // Line 1: Node Name + Selected Check Circle
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    Layout.fillWidth: true
                                    text: cellWrap.nodeName
                                    color: theme.text
                                    font.pixelSize: theme.fontSizeBody
                                    font.weight: cellWrap.nodeSelected ? Font.Bold : Font.Normal
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    visible: cellWrap.nodeSelected
                                    Layout.preferredWidth: 18
                                    Layout.preferredHeight: 18
                                    radius: 9
                                    color: theme.accentFill

                                    NetIcon {
                                        anchors.centerIn: parent
                                        name: "check"
                                        size: 12
                                        strokeWidth: 2.2
                                        color: theme.accentText
                                    }
                                }
                            }

                            // Line 2: Plain Protocol Text + Colored Delay Text / Bolt Icon
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    Layout.fillWidth: true
                                    text: cellWrap.nodeType
                                    color: theme.subtext
                                    font.pixelSize: theme.fontSizeCaption
                                    elide: Text.ElideRight
                                }

                                Item {
                                    implicitWidth: Math.max(24, cellWrap.nodeDelayText.length > 0 ? Math.ceil(delayLbl.implicitWidth) + 4 : 20)
                                    implicitHeight: 20

                                    Text {
                                        id: delayLbl
                                        visible: cellWrap.nodeDelayText.length > 0
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: cellWrap.nodeDelayText
                                        color: proxiesRoot.delayColorFor(cellWrap.nodeDelayLevel)
                                        font.pixelSize: theme.fontSizeCaption
                                        font.weight: Font.Bold
                                    }

                                    NetIcon {
                                        visible: cellWrap.nodeDelayText.length === 0
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: "bolt"
                                        size: 14
                                        color: delayMouse.containsMouse ? theme.accent : theme.faint
                                    }

                                    MouseArea {
                                        id: delayMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: controller.proxyInteractive ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        enabled: controller.proxyInteractive && !controller.busy
                                        onClicked: controller.testProxyNodeDelay(cellWrap.nodeName)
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
    // Source Switcher Dropdown Popup (attached to top-left title)
    // =========================================================================
    Popup {
        id: sourcePopup
        x: 22
        y: 52
        width: 256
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

            Repeater {
                model: [
                    {
                        value: "auto",
                        label: "自动跟随场景" + (controller.proxySourceLabel.length > 0 ? (" · " + controller.proxySourceLabel) : ""),
                        icon: "bolt"
                    },
                    {
                        value: "gateway",
                        label: "旁路由网关" + (controller.hasGatewaySource && controller.gatewaySourceLabel.length > 0
                            ? (" · " + controller.gatewaySourceLabel) : ""),
                        icon: "router"
                    },
                    {
                        value: "local",
                        label: "本机订阅" + (controller.localSourceLabel.length > 0
                            ? (" · " + controller.localSourceLabel) : ""),
                        icon: "profiles"
                    }
                ]
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool isCur: controller.proxySourceMode === modelData.value
                    Layout.fillWidth: true
                    implicitHeight: 38
                    radius: theme.rounded ? 10 : 0
                    color: srcItemMouse.containsMouse ? theme.hover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        NetIcon {
                            name: modelData.icon
                            size: 16
                            color: isCur ? theme.accent : theme.subtext
                        }

                        Text {
                            Layout.fillWidth: true
                            text: modelData.label
                            color: isCur ? theme.accent : theme.text
                            font.pixelSize: theme.fontSizeSmall
                            font.weight: isCur ? Font.Bold : Font.Normal
                            elide: Text.ElideRight
                        }

                        NetIcon {
                            visible: isCur
                            name: "check"
                            size: 15
                            color: theme.accent
                        }
                    }

                    MouseArea {
                        id: srcItemMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            controller.setProxySourceMode(modelData.value)
                            sourcePopup.close()
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // Overflow Menu Popup ([More] button)
    // =========================================================================
    Popup {
        id: moreMenuPopup
        x: Math.max(12, Math.floor(proxiesRoot.width - width - 22))
        y: 52
        width: 196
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
                color: hideBadMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    Text { Layout.fillWidth: true; text: "仅看可用节点"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                    NetIcon { visible: proxiesRoot.hideTimeoutNodes; name: "check"; size: 15; color: theme.accent }
                }
                MouseArea {
                    id: hideBadMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        proxiesRoot.hideTimeoutNodes = !proxiesRoot.hideTimeoutNodes
                        moreMenuPopup.close()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 36
                radius: theme.rounded ? 10 : 0
                color: tunStartMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon { name: "shield"; size: 15; color: theme.subtext }
                    Text { Layout.fillWidth: true; text: "启动本机代理"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                }
                MouseArea {
                    id: tunStartMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        proxiesRoot.startLocalTunNow()
                        moreMenuPopup.close()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 36
                radius: theme.rounded ? 10 : 0
                color: refNodesMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8
                    NetIcon { name: "refresh"; size: 15; color: theme.subtext }
                    Text { Layout.fillWidth: true; text: "刷新节点"; color: theme.text; font.pixelSize: theme.fontSizeSmall }
                }
                MouseArea {
                    id: refNodesMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        controller.refreshNow()
                        moreMenuPopup.close()
                    }
                }
            }
        }
    }

    // =========================================================================
    // All Groups Quick Jump Popup
    // =========================================================================
    Popup {
        id: allGroupsPopup
        x: Math.max(12, Math.floor(proxiesRoot.width - width - 22))
        y: 102
        width: 240
        height: Math.max(80, Math.min(320, controller.proxyGroupModel.count * 38 + 16))
        padding: 6
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: UiControls.NetCard {
            elevated: true
            customRadius: 16
            color: theme.surface
        }

        contentItem: ListView {
            clip: true
            model: controller.proxyGroupModel
            spacing: 2
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 5 }

            delegate: Rectangle {
                id: grpPopRow
                required property string name
                readonly property bool isSel: name === controller.selectedProxyGroup
                width: ListView.view ? ListView.view.width : 220
                height: 36
                radius: theme.rounded ? 10 : 0
                color: grpPopMouse.containsMouse ? theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: grpPopRow.name || ""
                        color: grpPopRow.isSel ? theme.accent : theme.text
                        font.pixelSize: theme.fontSizeSmall
                        font.weight: grpPopRow.isSel ? Font.Bold : Font.Normal
                        elide: Text.ElideRight
                    }

                    NetIcon {
                        visible: grpPopRow.isSel
                        name: "check"
                        size: 15
                        color: theme.accent
                    }
                }

                MouseArea {
                    id: grpPopMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        controller.selectProxyGroup(grpPopRow.name)
                        allGroupsPopup.close()
                    }
                }
            }
        }
    }
}
