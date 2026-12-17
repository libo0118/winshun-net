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
                    font.family: "Consolas"
                }

                Item { Layout.fillWidth: true }

                UiControls.NetIconPillGroup {
                    UiControls.NetIconButton {
                        iconName: "refresh"
                        size: 28
                        iconSize: 15
                        tooltip: "更新当前激活配置"
                        enabled: !controller.busy && controller.activeProfileId.length > 0
                        onClicked: controller.updateProfile(controller.activeProfileId)
                    }
                    UiControls.NetIconButton {
                        iconName: "folder"
                        size: 28
                        iconSize: 15
                        tooltip: "导入本地 YAML"
                        enabled: !controller.busy
                        onClicked: controller.importLocalProfile()
                    }
                    UiControls.NetIconButton {
                        iconName: "plus"
                        size: 28
                        iconSize: 15
                        tooltip: "添加订阅"
                        enabled: !controller.busy
                        onClicked: {
                            remoteNameField.text = ""
                            remoteUrlField.text = ""
                            addRemotePopup.open()
                        }
                    }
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
                    implicitHeight: profileGrid.implicitHeight + 92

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
                            model: controller.profileModel
                            delegate: UiControls.NetCard {
                                id: profCard
                                readonly property string pId: String(model.id || "")
                                readonly property string pName: String(model.name || "未命名配置")
                                readonly property bool isRemote: String(model.sourceType || "") === "remote"
                                readonly property bool isActive: Boolean(model.isSelected)
                                readonly property real pct: Math.max(0, Math.min(100, Number(model.usedPercent || 0)))
                                readonly property bool hasUsage: isRemote
                                    && String(model.usageText || "").length > 0
                                    && String(model.usageText || "") !== "无流量统计"
                                readonly property string errMsg: String(model.lastError || "")

                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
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
                                            text: (Number(model.proxyCount || 0) > 0
                                                ? (model.proxyCount + " 节点")
                                                : "未解析节点")
                                                + "  ·  " + (model.lastUpdated || "未更新")
                                            color: theme.subtext
                                            font.pixelSize: theme.fontSizeCaption
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Text {
                                            visible: profCard.isRemote && String(model.expireText || "").length > 0 && String(model.expireText || "") !== "--"
                                            text: String(model.expireText || "")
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
                                                text: String(model.usageText || "")
                                                color: theme.subtext
                                                font.pixelSize: theme.fontSizeCaption
                                                font.family: "Consolas"
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                text: Math.round(profCard.pct) + "%"
                                                color: profCard.pct >= 90 ? theme.delayBad : theme.subtext
                                                font.pixelSize: theme.fontSizeCaption
                                                font.family: "Consolas"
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

            // Bottom-Right FlClash Floating Action Button (+)
            Rectangle {
                id: addFab
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.rightMargin: 24
                anchors.bottomMargin: 22
                width: 52
                height: 52
                radius: theme.rounded ? 18 : 0
                color: fabMouse.containsMouse ? theme.withAlpha(theme.accentFill, 0.9) : theme.accentFill
                Behavior on color { ColorAnimation { duration: 100 } }

                Rectangle {
                    z: -1
                    x: 0
                    y: 2
                    width: parent.width
                    height: parent.height
                    radius: parent.radius
                    color: theme.cardShadow
                }

                NetIcon {
                    anchors.centerIn: parent
                    name: "plus"
                    size: 22
                    color: theme.accentText
                }

                MouseArea {
                    id: fabMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: addMenuPopup.open()
                }
            }
        }
    }

    // =========================================================================
    // Add Profile Quick Menu Popup (anchored above FAB)
    // =========================================================================
    Popup {
        id: addMenuPopup
        x: Math.max(16, profilesRoot.width - width - 24)
        y: Math.max(16, profilesRoot.height - height - 84)
        width: 220
        padding: 8
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: UiControls.NetCard {
            elevated: true
            customRadius: 16
            border.width: 1
            border.color: theme.hairline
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
        x: Math.max(16, Math.floor((profilesRoot.width - width) / 2))
        y: Math.max(16, Math.floor((profilesRoot.height - height) / 2))
        width: Math.max(320, Math.min(profilesRoot.width - 48, 460))
        modal: true
        focus: true
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        onOpened: controller.setDialogOpen(true)
        onClosed: controller.setDialogOpen(false)

        background: UiControls.NetCard {
            elevated: true
            customRadius: 20
            border.width: 1
            border.color: theme.hairline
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
                    monoFont: true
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
        x: Math.max(16, Math.floor((profilesRoot.width - width) / 2))
        y: Math.max(16, Math.floor((profilesRoot.height - height) / 2))
        width: Math.max(360, Math.min(profilesRoot.width - 48, 760))
        height: Math.max(280, Math.min(profilesRoot.height - 44, 540))
        modal: true
        focus: true
        padding: 18
        closePolicy: Popup.CloseOnEscape

        onOpened: controller.setDialogOpen(true)
        onClosed: controller.setDialogOpen(false)

        background: UiControls.NetCard {
            elevated: true
            customRadius: 20
            border.width: 1
            border.color: theme.hairline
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
        x: Math.max(16, Math.floor((profilesRoot.width - width) / 2))
        y: Math.max(16, Math.floor((profilesRoot.height - height) / 2))
        width: Math.max(300, Math.min(profilesRoot.width - 48, 380))
        modal: true
        focus: true
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        onOpened: controller.setDialogOpen(true)
        onClosed: controller.setDialogOpen(false)

        background: UiControls.NetCard {
            elevated: true
            customRadius: 20
            border.width: 1
            border.color: theme.hairline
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
