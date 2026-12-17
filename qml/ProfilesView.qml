import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Item {
    id: profilesRoot

    Component.onDestruction: controller.setDialogOpen(false)

    property string editingProfileId: ""
    property string editingProfileName: ""
    property string pendingDeleteId: ""
    property string pendingDeleteName: ""

    readonly property bool activeProfileIsRemote: {
        const _id = controller.activeProfileId
        const _cnt = controller.profileModel ? controller.profileModel.count : 0
        if (_id.length === 0 || _cnt <= 0) return false
        for (let i = 0; i < profileRepeater.count; ++i) {
            const it = profileRepeater.itemAt(i)
            if (it && it.pId === _id) {
                return Boolean(it.isRemote)
            }
        }
        return false
    }

    function handleEscape() {
        if (deleteConfirmPopup.visible) {
            deleteConfirmPopup.close()
            return true
        }
        if (yamlEditorPopup.visible) {
            yamlEditorPopup.close()
            return true
        }
        if (addMenuPopup.visible) {
            addMenuPopup.close()
            return true
        }
        if (addRemotePopup.visible) {
            addRemotePopup.close()
            return true
        }
        return false
    }

    function openYamlEditor(profileId, profileName) {
        editingProfileId = profileId
        editingProfileName = profileName
        yamlEditorArea.text = controller.readProfileYaml(profileId)
        yamlEditorPopup.open()
    }

    function openDeleteConfirm(profileId, profileName) {
        pendingDeleteId = profileId
        pendingDeleteName = profileName
        deleteConfirmPopup.open()
    }

    function openAddMenu(anchorItem) {
        if (anchorItem) {
            const pt = anchorItem.mapToItem(profilesRoot, anchorItem.width, anchorItem.height)
            addMenuPopup.x = Math.max(12, Math.min(profilesRoot.width - addMenuPopup.width - 16, Math.floor(pt.x - addMenuPopup.width)))
            addMenuPopup.y = Math.max(52, Math.floor(pt.y + 6))
        } else {
            addMenuPopup.x = Math.max(12, profilesRoot.width - addMenuPopup.width - 22)
            addMenuPopup.y = 52
        }
        addMenuPopup.open()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // 58px Autonomous View Header (FlClash Unified: [⟳] + [+ ▾])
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
                    text: "代理配置"
                    color: theme.text
                    font.pixelSize: theme.fontSizeTitle
                    font.weight: Font.Bold
                }

                Text {
                    visible: controller.profileModel.count > 0
                    text: String(controller.profileModel.count)
                    color: theme.subtext
                    font.pixelSize: theme.fontSizeSmall
                }

                Item { Layout.fillWidth: true }

                UiControls.NetIconPillGroup {
                    UiControls.NetIconButton {
                        iconName: "refresh"
                        size: 28
                        iconSize: 15
                        tooltip: profilesRoot.activeProfileIsRemote ? "更新当前激活订阅" : "当前为本地配置"
                        enabled: !controller.busy && profilesRoot.activeProfileIsRemote
                        onClicked: controller.updateProfile(controller.activeProfileId)
                    }
                }

                UiControls.NetButton {
                    id: addProfileBtn
                    compact: true
                    pill: true
                    primaryStyle: true
                    iconName: "plus"
                    text: "添加 ▾"
                    enabled: !controller.busy
                    onClicked: profilesRoot.openAddMenu(addProfileBtn)
                }
            }
        }

        // =====================================================================
        // Profile Cards Grid (Responsive 2-column / 1-column)
        // =====================================================================
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Empty state
            ColumnLayout {
                visible: controller.profileModel.count === 0
                anchors.centerIn: parent
                spacing: 10

                NetIcon {
                    Layout.alignment: Qt.AlignHCenter
                    name: "profiles"
                    size: 32
                    color: theme.faint
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "还没有代理配置"
                    color: theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "添加订阅链接或导入本地 Clash / Mihomo YAML 文件"
                    color: theme.subtext
                    font.pixelSize: theme.fontSizeSmall
                }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: 6
                    spacing: 10

                    UiControls.NetButton {
                        primaryStyle: true
                        iconName: "plus"
                        text: "添加订阅链接"
                        onClicked: {
                            remoteNameField.text = ""
                            remoteUrlField.text = ""
                            addRemotePopup.open()
                        }
                    }

                    UiControls.NetButton {
                        tonalStyle: true
                        iconName: "folder"
                        text: "导入本地文件"
                        onClicked: controller.importLocalProfile()
                    }
                }
            }

            ScrollView {
                id: profileScroll
                visible: controller.profileModel.count > 0
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

                Item {
                    width: profileScroll.availableWidth
                    implicitHeight: profileGrid.implicitHeight + 20

                    GridLayout {
                        id: profileGrid
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 22
                        anchors.rightMargin: 22
                        anchors.topMargin: 4
                        columns: profileScroll.availableWidth >= 680 ? 2 : 1
                        columnSpacing: 14
                        rowSpacing: 14

                        Repeater {
                            id: profileRepeater
                            model: controller.profileModel
                            delegate: UiControls.NetCard {
                                id: profCard

                                readonly property string pId: model ? String(model.id || "") : ""
                                readonly property string pName: model ? String(model.name || "未命名配置") : "未命名配置"
                                readonly property bool isRemote: model ? (String(model.sourceType || "") === "remote") : false
                                readonly property bool isActive: model ? Boolean(model.isSelected) : false
                                readonly property int pCount: model ? Number(model.proxyCount || 0) : 0
                                readonly property string pUpdated: model ? String(model.lastUpdated || "未更新") : "未更新"
                                readonly property string pExpire: model ? String(model.expireText || "") : ""
                                readonly property string pUsage: model ? String(model.usageText || "") : ""
                                readonly property real pct: model ? Math.max(0, Math.min(100, Number(model.usedPercent || 0))) : 0
                                readonly property bool hasUsage: isRemote
                                    && pUsage.length > 0
                                    && pUsage !== "无流量统计"
                                readonly property string errMsg: model ? String(model.lastError || "") : ""

                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.minimumWidth: 0
                                elevated: true
                                interactive: true
                                hovered: cardHoverMouse.containsMouse
                                selected: isActive
                                customRadius: 20
                                implicitHeight: profCol.implicitHeight + 32

                                MouseArea {
                                    id: cardHoverMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (!profCard.isActive && !controller.busy) {
                                            controller.activateProfile(profCard.pId)
                                        }
                                    }
                                }

                                ColumnLayout {
                                    id: profCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 16
                                    spacing: 12

                                    // Row 1: Title + Active dot + Type pill + Compact action icons
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Rectangle {
                                            visible: profCard.isActive
                                            Layout.preferredWidth: 8
                                            Layout.preferredHeight: 8
                                            radius: 4
                                            color: theme.accent
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: profCard.pName
                                            color: theme.text
                                            font.pixelSize: theme.fontSizeSection
                                            font.weight: Font.Bold
                                            elide: Text.ElideRight
                                        }

                                        UiControls.NetBadge {
                                            text: profCard.isRemote ? "订阅" : "本地"
                                            bgColor: profCard.isActive ? theme.accentSoft : theme.cardSurface
                                            textColor: profCard.isActive ? theme.accent : theme.subtext
                                            boldText: profCard.isActive
                                        }

                                        UiControls.NetIconButton {
                                            visible: profCard.isRemote
                                            iconName: "refresh"
                                            size: 28
                                            iconSize: 14
                                            tooltip: "更新订阅"
                                            enabled: !controller.busy
                                            onClicked: controller.updateProfile(profCard.pId)
                                        }

                                        UiControls.NetIconButton {
                                            iconName: "edit"
                                            size: 28
                                            iconSize: 14
                                            tooltip: "编辑 YAML"
                                            onClicked: profilesRoot.openYamlEditor(profCard.pId, profCard.pName)
                                        }

                                        UiControls.NetIconButton {
                                            iconName: "trash"
                                            size: 28
                                            iconSize: 14
                                            dangerStyle: true
                                            tooltip: "删除配置"
                                            enabled: !controller.busy
                                            onClicked: profilesRoot.openDeleteConfirm(profCard.pId, profCard.pName)
                                        }
                                    }

                                    // Row 2: Compact metadata line (nodes · updated time)
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        Text {
                                            text: (profCard.pCount > 0
                                                ? (profCard.pCount + " 节点")
                                                : "未解析节点")
                                                + "  ·  " + profCard.pUpdated
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Text {
                                            visible: profCard.isRemote && profCard.pExpire.length > 0 && profCard.pExpire !== "--"
                                            text: profCard.pExpire
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                        }
                                    }

                                    // Row 3: FlClash-style Thin 4px Quota Progress Bar
                                    ColumnLayout {
                                        visible: profCard.hasUsage
                                        Layout.fillWidth: true
                                        spacing: 5

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 4
                                            radius: 2
                                            color: theme.insetSurface

                                            Rectangle {
                                                width: Math.max(0, Math.min(parent.width, parent.width * (profCard.pct / 100.0)))
                                                height: parent.height
                                                radius: 2
                                                color: profCard.pct >= 90 ? theme.delayBad
                                                    : (profCard.pct >= 75 ? theme.delayWarn : theme.accent)
                                                Behavior on width { NumberAnimation { duration: 200 } }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                Layout.fillWidth: true
                                                text: profCard.pUsage
                                                color: theme.subtext
                                                font.pixelSize: theme.fontSizeCaption
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                text: Math.round(profCard.pct) + "%"
                                                color: profCard.pct >= 90 ? theme.delayBad : theme.subtext
                                                font.pixelSize: theme.fontSizeCaption
                                            }
                                        }
                                    }

                                    // Error hint (only when last update failed)
                                    Text {
                                        visible: profCard.errMsg.length > 0
                                        Layout.fillWidth: true
                                        text: profCard.errMsg
                                        color: theme.delayBad
                                        font.pixelSize: theme.fontSizeCaption
                                        elide: Text.ElideRight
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
    // Add Profile Quick Menu Popup (anchored below header [+ ▾] button)
    // =========================================================================
    Popup {
        id: addMenuPopup
        width: 220
        padding: 8
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: UiControls.NetCard {
            elevated: true
            customRadius: 16
        }

        contentItem: ColumnLayout {
            spacing: 4

            UiControls.NetButton {
                Layout.fillWidth: true
                subtleStyle: true
                iconName: "link"
                text: "通过 URL 添加订阅"
                onClicked: {
                    addMenuPopup.close()
                    remoteNameField.text = ""
                    remoteUrlField.text = ""
                    addRemotePopup.open()
                }
            }

            UiControls.NetButton {
                Layout.fillWidth: true
                subtleStyle: true
                iconName: "folder"
                text: "导入本地 YAML 文件"
                onClicked: {
                    addMenuPopup.close()
                    controller.importLocalProfile()
                }
            }

            UiControls.NetButton {
                Layout.fillWidth: true
                subtleStyle: true
                iconName: "edit"
                text: "新建空白配置"
                onClicked: {
                    addMenuPopup.close()
                    controller.createBlankProfile()
                }
            }
        }
    }

    // =========================================================================
    // Add Remote Subscription Dialog
    // =========================================================================
    Popup {
        id: addRemotePopup
        anchors.centerIn: Overlay.overlay
        width: Math.max(320, Math.min((Overlay.overlay ? Overlay.overlay.width : 980) - 48, 460))
        modal: true
        focus: true
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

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
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: "添加订阅链接"
                    color: theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                }
                UiControls.NetCloseButton {
                    onClicked: addRemotePopup.close()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Text { text: "配置名称（可选）"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                UiControls.NetTextField {
                    id: remoteNameField
                    Layout.fillWidth: true
                    placeholderText: "留空自动从链接命名"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Text { text: "订阅地址 URL"; color: theme.subtext; font.pixelSize: theme.fontSizeCaption }
                UiControls.NetTextField {
                    id: remoteUrlField
                    Layout.fillWidth: true
                    placeholderText: "https://example.com/clash.yaml"
                    Keys.onReturnPressed: {
                        if (remoteUrlField.text.trim().length > 0) {
                            controller.addRemoteProfile(remoteNameField.text.trim(), remoteUrlField.text.trim())
                            addRemotePopup.close()
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiControls.NetButton {
                    subtleStyle: true
                    text: "取消"
                    onClicked: addRemotePopup.close()
                }
                UiControls.NetButton {
                    primaryStyle: true
                    text: "下载并导入"
                    enabled: remoteUrlField.text.trim().length > 0 && !controller.busy
                    onClicked: {
                        controller.addRemoteProfile(remoteNameField.text.trim(), remoteUrlField.text.trim())
                        addRemotePopup.close()
                    }
                }
            }
        }
    }

    // =========================================================================
    // YAML Source Editor Dialog
    // =========================================================================
    Popup {
        id: yamlEditorPopup
        anchors.centerIn: Overlay.overlay
        width: Math.max(360, Math.min((Overlay.overlay ? Overlay.overlay.width : 980) - 48, 760))
        height: Math.max(280, Math.min((Overlay.overlay ? Overlay.overlay.height : 680) - 44, 540))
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
                    text: "编辑 YAML · " + profilesRoot.editingProfileName
                    color: theme.text
                    font.pixelSize: theme.fontSizeSection
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                UiControls.NetCloseButton {
                    onClicked: yamlEditorPopup.close()
                }
            }

            UiControls.NetTextArea {
                id: yamlEditorArea
                Layout.fillWidth: true
                Layout.fillHeight: true
                monoFont: true
                placeholderText: "# Clash / Mihomo YAML 配置"
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                UiControls.NetButton {
                    subtleStyle: true
                    iconName: "copy"
                    text: "复制"
                    onClicked: controller.copyText(yamlEditorArea.text)
                }

                Item { Layout.fillWidth: true }

                UiControls.NetButton {
                    subtleStyle: true
                    text: "取消"
                    onClicked: yamlEditorPopup.close()
                }

                UiControls.NetButton {
                    primaryStyle: true
                    text: "保存"
                    enabled: !controller.busy && profilesRoot.editingProfileId.length > 0
                    onClicked: {
                        controller.saveProfileYaml(profilesRoot.editingProfileId, yamlEditorArea.text)
                        yamlEditorPopup.close()
                    }
                }
            }
        }
    }

    // =========================================================================
    // Delete Profile Confirmation Dialog
    // =========================================================================
    Popup {
        id: deleteConfirmPopup
        anchors.centerIn: Overlay.overlay
        width: Math.max(300, Math.min((Overlay.overlay ? Overlay.overlay.width : 980) - 48, 380))
        modal: true
        focus: true
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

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
            spacing: 14

            Text {
                text: "删除配置"
                color: theme.text
                font.pixelSize: theme.fontSizeSection
                font.weight: Font.Bold
            }

            Text {
                Layout.fillWidth: true
                text: "确认删除「" + profilesRoot.pendingDeleteName + "」？本地 YAML 文件将被永久移除。"
                color: theme.subtext
                font.pixelSize: theme.fontSizeSmall
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Item { Layout.fillWidth: true }
                UiControls.NetButton {
                    subtleStyle: true
                    text: "取消"
                    onClicked: deleteConfirmPopup.close()
                }
                UiControls.NetButton {
                    dangerStyle: true
                    text: "确认删除"
                    onClicked: {
                        controller.deleteProfile(profilesRoot.pendingDeleteId)
                        deleteConfirmPopup.close()
                    }
                }
            }
        }
    }
}
