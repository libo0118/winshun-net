import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes

Item {
    component NetCard: Rectangle {
        id: netCard
        property bool elevated: false
        property bool blockTone: false
        property bool tonal: false
        property bool selected: false
        property bool highlighted: false
        property bool interactive: false
        property bool hovered: false
        property real customRadius: -1
        property color accentColor: theme.accent

        readonly property bool isSelectedVisual: selected || highlighted

        radius: customRadius >= 0
            ? (theme.rounded ? customRadius : 0)
            : (theme.rounded ? 20 : 0)
        color: (blockTone || tonal)
            ? theme.cardSurface
            : (interactive && hovered ? theme.cardSurface : theme.surface)
        border.width: isSelectedVisual ? 1.5 : (elevated ? 1 : 0)
        border.color: isSelectedVisual
            ? accentColor
            : (elevated ? theme.cardBorder : "transparent")

        // Dual-layer soft non-shader elevation shadows (zero MultiEffect)
        Rectangle {
            z: -2
            visible: netCard.elevated && !netCard.clip
            x: -1
            y: 3
            width: parent.width + 2
            height: parent.height
            radius: parent.radius > 0 ? parent.radius + 1 : 0
            color: theme.withAlpha(theme.cardShadow, theme.dark ? 0.45 : 0.55)
        }

        Rectangle {
            z: -1
            visible: netCard.elevated && !netCard.clip
            x: 0
            y: 1
            width: parent.width
            height: parent.height
            radius: parent.radius
            color: theme.cardShadow
        }
    }

    component NetButton: Button {
        id: netBtn
        property bool primaryStyle: false
        property bool tonalStyle: false
        property bool meshStyle: false
        property bool dangerStyle: false
        property bool successStyle: false
        property bool subtleStyle: false
        property bool compact: false
        property bool pill: true
        property string iconName: ""

        implicitHeight: compact ? 30 : 34
        leftPadding: compact ? 12 : 16
        rightPadding: compact ? 12 : 16
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        readonly property color rawTextColor: primaryStyle
            ? theme.accentText
            : (meshStyle
                ? theme.meshAccentText
                : (tonalStyle
                    ? theme.accent
                    : (successStyle
                        ? theme.delayGood
                        : (dangerStyle ? theme.delayBad : theme.text))))
        // Disabled buttons always use readable theme.faint on theme.insetSurface (never white on light gray)
        readonly property color effectiveTextColor: enabled ? rawTextColor : theme.faint

        contentItem: Row {
            spacing: netBtn.iconName.length > 0 && netBtn.text.length > 0 ? 6 : 0
            anchors.centerIn: parent

            NetIcon {
                visible: netBtn.iconName.length > 0
                name: netBtn.iconName
                size: netBtn.compact ? 14 : 16
                color: netBtn.effectiveTextColor
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                visible: netBtn.text.length > 0
                text: netBtn.text
                color: netBtn.effectiveTextColor
                font.pixelSize: netBtn.compact ? theme.fontSizeCaption : theme.fontSizeSmall
                font.weight: (netBtn.primaryStyle || netBtn.meshStyle || netBtn.tonalStyle || netBtn.successStyle) ? Font.Bold : Font.Normal
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        background: Rectangle {
            radius: theme.rounded
                ? (netBtn.pill ? Math.floor(height / 2) : 12)
                : 0
            color: !netBtn.enabled
                ? (netBtn.subtleStyle ? "transparent" : theme.insetSurface)
                : (netBtn.primaryStyle
                    ? (netBtn.down ? theme.pressed : (netBtn.hovered ? theme.withAlpha(theme.accentFill, 0.90) : theme.accentFill))
                    : (netBtn.meshStyle
                        ? (netBtn.down ? theme.withAlpha(theme.meshAccent, 0.78) : (netBtn.hovered ? theme.withAlpha(theme.meshAccent, 0.90) : theme.meshAccent))
                        : (netBtn.tonalStyle
                            ? (netBtn.down ? theme.withAlpha(theme.accent, 0.24) : (netBtn.hovered ? theme.withAlpha(theme.accent, 0.18) : theme.accentSoft))
                            : (netBtn.successStyle
                                ? (netBtn.down ? theme.withAlpha(theme.delayGood, 0.24) : (netBtn.hovered ? theme.withAlpha(theme.delayGood, 0.18) : theme.withAlpha(theme.delayGood, 0.12)))
                                : (netBtn.dangerStyle
                                    ? (netBtn.down ? theme.withAlpha(theme.delayBad, 0.24) : (netBtn.hovered ? theme.withAlpha(theme.delayBad, 0.16) : theme.withAlpha(theme.delayBad, 0.10)))
                                    : (netBtn.subtleStyle
                                        ? (netBtn.down ? theme.insetSurface : (netBtn.hovered ? theme.hover : "transparent"))
                                        : (netBtn.down ? theme.insetSurface : (netBtn.hovered ? theme.insetSurface : theme.cardSurface))))))))
            border.width: (!netBtn.enabled && !netBtn.subtleStyle) ? 1 : 0
            border.color: (!netBtn.enabled && !netBtn.subtleStyle) ? theme.cardBorder : "transparent"
        }
    }

    component NetIconButton: Button {
        id: netIconBtn
        property string iconName: ""
        property color iconColor: theme.text
        property real iconSize: 16
        property real iconStrokeWidth: 1.8
        property real size: -1
        property real buttonSize: -1
        property bool compact: false
        property bool tonal: false
        property bool primaryStyle: false
        property bool dangerStyle: false
        property bool filledIcon: false
        property bool active: false
        property color activeColor: theme.accent
        property string tooltip: ""
        property string tooltipText: ""

        readonly property string effectiveTooltip: tooltip.length > 0 ? tooltip : tooltipText
        readonly property real effectiveSize: buttonSize > 0
            ? buttonSize
            : (size > 0 ? size : (compact ? 28 : 34))

        implicitWidth: effectiveSize
        implicitHeight: effectiveSize
        padding: 0
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        ToolTip.visible: hovered && effectiveTooltip.length > 0
        ToolTip.text: effectiveTooltip
        ToolTip.delay: 450

        readonly property color rawIconColor: primaryStyle
            ? theme.accentText
            : (dangerStyle
                ? theme.delayBad
                : (active ? activeColor : iconColor))

        contentItem: Item {
            NetIcon {
                anchors.centerIn: parent
                name: netIconBtn.iconName
                size: netIconBtn.iconSize
                strokeWidth: netIconBtn.iconStrokeWidth
                filled: netIconBtn.filledIcon || netIconBtn.active
                color: netIconBtn.enabled ? netIconBtn.rawIconColor : theme.faint
            }
        }

        background: Rectangle {
            radius: theme.rounded ? Math.floor(height / 2) : 0
            color: !netIconBtn.enabled
                ? (netIconBtn.tonal ? theme.insetSurface : "transparent")
                : (netIconBtn.primaryStyle
                    ? (netIconBtn.down ? theme.pressed : (netIconBtn.hovered ? theme.withAlpha(theme.accentFill, 0.88) : theme.accentFill))
                    : (netIconBtn.dangerStyle
                        ? (netIconBtn.hovered ? theme.withAlpha(theme.delayBad, 0.16) : "transparent")
                        : (netIconBtn.active
                            ? theme.withAlpha(netIconBtn.activeColor, theme.dark ? 0.20 : 0.14)
                            : (netIconBtn.tonal
                                ? (netIconBtn.down ? theme.insetSurface : (netIconBtn.hovered ? theme.insetSurface : theme.surface))
                                : (netIconBtn.down ? theme.insetSurface : (netIconBtn.hovered ? theme.hover : "transparent"))))))
            border.width: (netIconBtn.tonal && !netIconBtn.active && !netIconBtn.primaryStyle) ? 1 : 0
            border.color: (netIconBtn.tonal && !netIconBtn.active && !netIconBtn.primaryStyle) ? theme.cardBorder : "transparent"
        }
    }

    component NetIconPillGroup: Rectangle {
        id: pillGroup
        default property alias items: pillRow.data
        implicitWidth: pillRow.implicitWidth + 6
        implicitHeight: 34
        radius: theme.rounded ? 17 : 0
        color: theme.surface
        border.width: 1
        border.color: theme.cardBorder

        RowLayout {
            id: pillRow
            anchors.fill: parent
            anchors.leftMargin: 3
            anchors.rightMargin: 3
            spacing: 2
        }
    }

    component NetBadge: Rectangle {
        id: netPill
        property string tone: "neutral"
        property string text: ""
        property string labelText: ""
        property bool showDot: false
        property bool compact: false
        property bool boldText: false
        property int horizontalPad: -1
        property int maxLabelWidth: 0
        property int badgeHeight: -1
        property color bgColor: "transparent"
        property color textColor: "transparent"
        property color dotColor: "transparent"
        property color customBg: "transparent"
        property color customText: "transparent"
        property color customDot: "transparent"

        readonly property string effectiveText: text.length > 0 ? text : labelText
        readonly property color resolvedBg: {
            if (customBg.a > 0.01) return customBg
            if (bgColor.a > 0.01) return bgColor
            if (tone === "accent" || tone === "info") return theme.accentSoft
            if (tone === "mesh") return theme.meshAccentSoft
            if (tone === "success") return theme.withAlpha(theme.delayGood, theme.dark ? 0.20 : 0.13)
            if (tone === "warning") return theme.withAlpha(theme.delayWarn, theme.dark ? 0.20 : 0.14)
            if (tone === "danger") return theme.withAlpha(theme.delayBad, theme.dark ? 0.20 : 0.13)
            return theme.cardSurface
        }
        readonly property color resolvedText: {
            if (customText.a > 0.01) return customText
            if (textColor.a > 0.01) return textColor
            if (tone === "accent" || tone === "info") return theme.accent
            if (tone === "mesh") return theme.meshAccent
            if (tone === "success") return theme.delayGood
            if (tone === "warning") return theme.delayWarn
            if (tone === "danger") return theme.delayBad
            return theme.subtext
        }
        readonly property bool hasDot: showDot || dotColor.a > 0.01 || customDot.a > 0.01
        readonly property color resolvedDot: customDot.a > 0.01
            ? customDot
            : (dotColor.a > 0.01 ? dotColor : resolvedText)

        readonly property int hPad: horizontalPad >= 0 ? horizontalPad : (compact ? 7 : 9)
        readonly property int dotSpace: hasDot ? 11 : 0
        readonly property int measuredW: Math.ceil(pillLbl.implicitWidth) + 2
        readonly property int effectiveLabelW: maxLabelWidth > 0 ? Math.min(measuredW, maxLabelWidth) : measuredW

        implicitWidth: effectiveLabelW + dotSpace + hPad * 2
        implicitHeight: badgeHeight > 0 ? badgeHeight : (compact ? 20 : 22)
        radius: theme.rounded ? Math.floor(implicitHeight / 2) : 0
        color: resolvedBg
        border.width: 0

        Row {
            anchors.centerIn: parent
            spacing: 5

            Rectangle {
                visible: netPill.hasDot
                width: 6
                height: 6
                radius: 3
                color: netPill.resolvedDot
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                id: pillLbl
                width: netPill.maxLabelWidth > 0 ? netPill.effectiveLabelW : implicitWidth
                horizontalAlignment: Text.AlignHCenter
                text: netPill.effectiveText
                color: netPill.resolvedText
                font.pixelSize: theme.fontSizeCaption
                font.weight: (netPill.boldText || netPill.tone !== "neutral") ? Font.Bold : Font.Normal
                elide: netPill.maxLabelWidth > 0 ? Text.ElideRight : Text.ElideNone
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }

    component NetSwitch: Switch {
        id: netSw
        property bool boldLabel: false
        property color activeColor: theme.accentFill
        readonly property int trackWidth: 44
        readonly property int trackHeight: 26

        implicitWidth: leftPadding + rightPadding
            + (netSw.text.length > 0 ? (trackWidth + spacing + switchLbl.implicitWidth) : trackWidth)
        implicitHeight: Math.max(trackHeight, switchLbl.implicitHeight)
        leftPadding: 0
        rightPadding: 0
        spacing: netSw.text.length > 0 ? 10 : 0
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        indicator: Rectangle {
            width: netSw.trackWidth
            height: netSw.trackHeight
            implicitWidth: netSw.trackWidth
            implicitHeight: netSw.trackHeight
            x: netSw.leftPadding
            y: Math.floor((netSw.height - height) / 2)
            radius: theme.rounded ? Math.floor(height / 2) : 2
            color: !netSw.enabled
                ? (netSw.checked
                    ? theme.withAlpha(netSw.activeColor, 0.45)
                    : (theme.dark ? "#2B303A" : "#DCE2EC"))
                : (netSw.checked
                    ? netSw.activeColor
                    : (theme.dark ? theme.insetSurface : "#CFD6E2"))
            border.width: !netSw.checked ? 1 : 0
            border.color: !netSw.checked
                ? (theme.dark ? theme.cardBorder : "#BAC3D3")
                : "transparent"

            Rectangle {
                width: 20
                height: 20
                y: 3
                x: netSw.checked ? (parent.width - width - 3) : 3
                radius: theme.rounded ? 10 : 1
                color: "#FFFFFF"
                Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
            }
        }

        contentItem: Text {
            id: switchLbl
            visible: netSw.text.length > 0
            text: netSw.text
            color: netSw.enabled ? theme.text : theme.faint
            font.pixelSize: theme.fontSizeBody
            font.weight: netSw.boldLabel ? Font.Bold : Font.Normal
            leftPadding: netSw.text.length > 0 ? (netSw.trackWidth + netSw.spacing) : 0
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Item {}
    }

    component NetCheckBox: CheckBox {
        id: netCb
        property color activeColor: theme.accentFill
        readonly property int boxSize: 18
        implicitWidth: leftPadding + rightPadding
            + (netCb.text.length > 0 ? (boxSize + spacing + netCbLbl.implicitWidth) : boxSize)
        implicitHeight: Math.max(24, netCbLbl.implicitHeight)
        leftPadding: 0
        rightPadding: 0
        spacing: netCb.text.length > 0 ? 8 : 0
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        indicator: Rectangle {
            width: netCb.boxSize
            height: netCb.boxSize
            implicitWidth: netCb.boxSize
            implicitHeight: netCb.boxSize
            x: netCb.leftPadding
            y: Math.floor((netCb.height - height) / 2)
            radius: theme.rounded ? 5 : 0
            color: netCb.checked
                ? (netCb.enabled ? netCb.activeColor : theme.withAlpha(netCb.activeColor, 0.45))
                : (netCb.hovered && netCb.enabled ? theme.insetSurface : theme.cardSurface)
            border.width: netCb.checked ? 0 : 1
            border.color: netCb.hovered ? netCb.activeColor : theme.hairline

            NetIcon {
                visible: netCb.checked
                anchors.centerIn: parent
                name: "check"
                size: 13
                strokeWidth: 2.2
                color: theme.accentText
            }
        }

        contentItem: Text {
            id: netCbLbl
            visible: netCb.text.length > 0
            text: netCb.text
            color: netCb.enabled ? theme.text : theme.faint
            font.pixelSize: theme.fontSizeSmall
            font.weight: Font.Normal
            leftPadding: netCb.text.length > 0 ? (netCb.boxSize + netCb.spacing) : 0
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Item {}
    }

    component NetTextField: TextField {
        id: netTf
        property bool monoFont: false
        property bool monospace: false
        implicitHeight: 34
        leftPadding: 11
        rightPadding: 11
        color: enabled ? theme.text : theme.faint
        placeholderTextColor: theme.faint
        selectedTextColor: theme.accentText
        selectionColor: theme.accentFill
        font.pixelSize: theme.fontSizeSmall
        font.weight: Font.Normal
        font.family: (monoFont || monospace) ? "Consolas" : Qt.application.font.family
        verticalAlignment: TextInput.AlignVCenter
        background: Rectangle {
            color: netTf.readOnly ? theme.cardSurface : theme.surface
            radius: theme.rounded ? 10 : 0
            border.width: netTf.activeFocus ? 1.5 : 1
            border.color: netTf.activeFocus ? theme.accent : theme.hairline
        }
    }

    component NetTextArea: ScrollView {
        id: netTaWrap
        property alias text: netTa.text
        property alias placeholderText: netTa.placeholderText
        property alias readOnly: netTa.readOnly
        property bool monospace: false
        property bool monoFont: false
        property bool fieldActiveFocus: netTa.activeFocus

        implicitHeight: 110
        contentWidth: availableWidth
        clip: true
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 6 }

        background: Rectangle {
            color: netTa.readOnly ? theme.cardSurface : theme.surface
            radius: theme.rounded ? 12 : 0
            border.width: netTa.activeFocus ? 1.5 : 1
            border.color: netTa.activeFocus ? theme.accent : theme.hairline
        }

        TextArea {
            id: netTa
            color: theme.text
            placeholderTextColor: theme.faint
            selectedTextColor: theme.accentText
            selectionColor: theme.accentFill
            font.pixelSize: theme.fontSizeSmall
            font.weight: Font.Normal
            font.family: (netTaWrap.monospace || netTaWrap.monoFont) ? "Consolas" : Qt.application.font.family
            wrapMode: TextEdit.Wrap
            padding: 10
            background: Item {}
        }
    }

    component NetComboBox: ComboBox {
        id: netCombo
        property var optionLabels: []
        implicitHeight: 34
        implicitWidth: 160
        leftPadding: 11
        rightPadding: 28
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        function labelAt(idx) {
            if (idx < 0) return ""
            if (optionLabels && idx < optionLabels.length) return String(optionLabels[idx])
            if (model && idx < model.length) return String(model[idx])
            return ""
        }

        contentItem: Text {
            text: netCombo.currentIndex >= 0 ? netCombo.labelAt(netCombo.currentIndex) : netCombo.displayText
            color: netCombo.enabled ? theme.text : theme.faint
            font.pixelSize: theme.fontSizeSmall
            font.weight: Font.Normal
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            leftPadding: 0
            rightPadding: 4
        }

        indicator: NetIcon {
            x: netCombo.width - width - 9
            y: Math.floor((netCombo.height - height) / 2)
            name: "chevron_down"
            size: 14
            color: netCombo.hovered ? theme.text : theme.subtext
        }

        background: Rectangle {
            color: netCombo.hovered && netCombo.enabled ? theme.cardSurface : theme.surface
            radius: theme.rounded ? 10 : 0
            border.width: 1
            border.color: (netCombo.popup && netCombo.popup.visible) ? theme.accent : theme.hairline
        }

        delegate: ItemDelegate {
            id: comboDel
            width: ListView.view ? ListView.view.width : netCombo.width
            implicitHeight: 32
            highlighted: netCombo.highlightedIndex === index
            hoverEnabled: true
            contentItem: Text {
                text: netCombo.labelAt(index)
                color: comboDel.highlighted ? theme.accentText : theme.text
                font.pixelSize: theme.fontSizeSmall
                font.weight: netCombo.currentIndex === index ? Font.Bold : Font.Normal
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: theme.rounded ? 8 : 0
                color: comboDel.highlighted
                    ? theme.accentFill
                    : (comboDel.hovered ? theme.hover : "transparent")
            }
        }

        popup: Popup {
            y: netCombo.height + 3
            width: Math.max(120, netCombo.width)
            implicitHeight: Math.max(40, Math.min(comboListView.contentHeight + 8, 240))
            padding: 4
            contentItem: ListView {
                id: comboListView
                clip: true
                implicitHeight: contentHeight
                model: netCombo.popup.visible ? netCombo.delegateModel : null
                currentIndex: netCombo.highlightedIndex
                ScrollIndicator.vertical: ScrollIndicator {}
            }
            background: NetCard {
                elevated: true
                customRadius: 12
                color: theme.surface
            }
        }
    }

    component NetCloseButton: NetIconButton {
        iconName: "close"
        iconSize: 15
        buttonSize: 28
        dangerStyle: true
        tooltipText: "关闭"
    }

    component NetSegmentedBar: Rectangle {
        id: segBar
        property var options: []
        property var model: []
        property var items: []
        property string currentValue: ""
        property int currentIndex: 0
        property bool compact: false
        property bool surfacePill: false
        property color activeColor: theme.accentFill
        property color activeTextColor: theme.accentText
        signal activated(var value)
        signal indexActivated(int index)

        readonly property bool isValueMode: Array.isArray(options) && options.length > 0
        readonly property var effectiveItems: isValueMode
            ? options
            : ((Array.isArray(model) && model.length > 0)
                ? model
                : (Array.isArray(items) ? items : []))

        implicitHeight: compact ? 34 : 38
        implicitWidth: Math.max(156, segRow.implicitWidth + 10)
        radius: theme.rounded ? Math.floor(height / 2) : 0
        color: theme.insetSurface
        border.width: 0

        RowLayout {
            id: segRow
            anchors.fill: parent
            anchors.margins: 3
            spacing: 2

            Repeater {
                model: segBar.effectiveItems
                delegate: Rectangle {
                    id: segItem
                    required property var modelData
                    required property int index

                    readonly property string itemValue: (typeof modelData === "object" && modelData !== null && modelData.value !== undefined)
                        ? String(modelData.value) : String(modelData)
                    readonly property string itemLabel: (typeof modelData === "object" && modelData !== null && modelData.label !== undefined)
                        ? String(modelData.label) : String(modelData)
                    readonly property string itemIcon: (typeof modelData === "object" && modelData !== null && modelData.icon !== undefined)
                        ? String(modelData.icon) : ""
                    readonly property bool isActive: segBar.isValueMode
                        ? (segBar.currentValue === itemValue)
                        : (segBar.currentIndex === index)

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    implicitWidth: Math.max(46, Math.ceil(segInner.implicitWidth) + 22)
                    radius: theme.rounded ? Math.floor(height / 2) : 0
                    color: isActive
                        ? (segBar.surfacePill
                            ? (theme.dark ? theme.surface : "#FFFFFF")
                            : (segBar.enabled ? segBar.activeColor : theme.withAlpha(segBar.activeColor, 0.55)))
                        : (segMouse.containsMouse && segBar.enabled ? theme.hover : "transparent")
                    border.width: (isActive && segBar.surfacePill) ? 1 : 0
                    border.color: (isActive && segBar.surfacePill) ? theme.cardBorder : "transparent"

                    Row {
                        id: segInner
                        anchors.centerIn: parent
                        spacing: 5

                        NetIcon {
                            visible: segItem.itemIcon.length > 0
                            name: segItem.itemIcon
                            size: 14
                            color: segItem.isActive
                                ? (segBar.surfacePill ? segBar.activeColor : segBar.activeTextColor)
                                : theme.subtext
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            text: segItem.itemLabel
                            color: segItem.isActive
                                ? (segBar.surfacePill ? theme.text : segBar.activeTextColor)
                                : (segBar.enabled ? theme.subtext : theme.faint)
                            font.pixelSize: segBar.compact ? theme.fontSizeCaption : theme.fontSizeSmall
                            font.weight: segItem.isActive ? Font.Bold : Font.Normal
                            verticalAlignment: Text.AlignVCenter
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: segMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: segBar.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        enabled: segBar.enabled
                        onClicked: {
                            if (segBar.isValueMode) {
                                if (segBar.currentValue !== segItem.itemValue) {
                                    segBar.activated(segItem.itemValue)
                                    segBar.indexActivated(segItem.index)
                                }
                            } else {
                                if (segBar.currentIndex !== segItem.index) {
                                    segBar.activated(segItem.index)
                                    segBar.indexActivated(segItem.index)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    component NetSparkline: Item {
        id: sparkRoot
        property var samples: []
        property var values: []
        property color lineColor: theme.chartDownload
        property color strokeColor: "transparent"
        property color fillColor: "transparent"
        property real lineWidth: 2.0

        readonly property var effectiveValues: (Array.isArray(samples) && samples.length > 0)
            ? samples
            : (Array.isArray(values) ? values : [])
        readonly property color effectiveLineColor: strokeColor.a > 0.01 ? strokeColor : lineColor
        readonly property color effectiveFillColor: fillColor.a > 0.01 ? fillColor : effectiveLineColor

        implicitHeight: 50
        clip: true

        function buildPaths(w, h, vals) {
            if (w <= 4 || h <= 4) return { stroke: "", fill: "" }
            const src = Array.isArray(vals) ? vals : []
            const pts = []
            let maxVal = 0
            for (let i = 0; i < src.length; ++i) {
                const v = Number(src[i])
                const safe = (isFinite(v) && v > 0) ? v : 0
                if (safe > maxVal) maxVal = safe
                pts.push(safe)
            }
            const padTop = 5
            const padBottom = 4
            const usableH = Math.max(4, h - padTop - padBottom)
            const baseY = h - padBottom

            const coords = []
            if (pts.length < 2) {
                const y0 = baseY - (maxVal > 0 ? usableH * 0.45 : 2.5)
                coords.push({ x: 0, y: y0 })
                coords.push({ x: w, y: y0 })
            } else {
                const scaleMax = maxVal > 0 ? maxVal * 1.12 : 1.0
                for (let i = 0; i < pts.length; ++i) {
                    const x = (i / (pts.length - 1)) * w
                    const ratio = maxVal > 0 ? (pts[i] / scaleMax) : 0.06
                    const y = baseY - ratio * usableH
                    coords.push({ x: x, y: y })
                }
            }

            let d = "M " + coords[0].x.toFixed(1) + " " + coords[0].y.toFixed(1)
            for (let i = 0; i < coords.length - 1; ++i) {
                const p0 = coords[i]
                const p1 = coords[i + 1]
                const mx = ((p0.x + p1.x) * 0.5).toFixed(1)
                const my = ((p0.y + p1.y) * 0.5).toFixed(1)
                if (i === 0) d += " L " + mx + " " + my
                else d += " Q " + p0.x.toFixed(1) + " " + p0.y.toFixed(1) + " " + mx + " " + my
            }
            const last = coords[coords.length - 1]
            d += " L " + last.x.toFixed(1) + " " + last.y.toFixed(1)
            const fillD = d + " L " + w.toFixed(1) + " " + h.toFixed(1) + " L 0 " + h.toFixed(1) + " Z"
            return { stroke: d, fill: fillD }
        }

        readonly property var computedPaths: visible
            ? buildPaths(width, height, effectiveValues)
            : ({ stroke: "", fill: "" })

        // Lightweight horizontal guide lines (pure Rectangles, zero extra ShapePath)
        Rectangle {
            visible: sparkRoot.height > 12
            x: 0
            y: Math.round(5 + Math.max(4, sparkRoot.height - 9) * 0.34)
            width: sparkRoot.width
            height: 1
            color: theme.hairline
        }

        Rectangle {
            visible: sparkRoot.height > 12
            x: 0
            y: Math.round(5 + Math.max(4, sparkRoot.height - 9) * 0.68)
            width: sparkRoot.width
            height: 1
            color: theme.hairline
        }

        Shape {
            visible: sparkRoot.visible
            anchors.fill: parent
            preferredRendererType: controller.hardwareAccelerated ? Shape.CurveRenderer : Shape.GeometryRenderer

            ShapePath {
                strokeColor: "transparent"
                strokeWidth: 0
                fillGradient: LinearGradient {
                    x1: 0; y1: 0
                    x2: 0; y2: Math.max(1, sparkRoot.height)
                    GradientStop { position: 0.0; color: theme.withAlpha(sparkRoot.effectiveFillColor, theme.dark ? 0.28 : 0.20) }
                    GradientStop { position: 1.0; color: theme.withAlpha(sparkRoot.effectiveFillColor, theme.dark ? 0.04 : 0.03) }
                }
                PathSvg { path: sparkRoot.computedPaths.fill }
            }

            ShapePath {
                strokeColor: sparkRoot.effectiveLineColor
                strokeWidth: sparkRoot.lineWidth
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: sparkRoot.computedPaths.stroke }
            }
        }
    }

    component NetWavyProgress: Item {
        id: wavyRoot
        property real value: 0.0
        property color activeColor: theme.accentFill
        property color trackColor: theme.insetSurface
        property real amplitude: 2.5
        property real wavelength: 14.0

        implicitHeight: 12
        implicitWidth: 160

        readonly property real clamped: Math.max(0.0, Math.min(1.0, Number(value) || 0.0))

        function buildWavePath(w, h, val) {
            if (w <= 8 || h <= 2 || val <= 0.005) return ""
            const padX = 3
            const usableW = Math.max(1, w - padX * 2)
            const splitX = padX + usableW * val
            const midY = h * 0.5
            const steps = Math.max(8, Math.ceil((splitX - padX) / 2.0))
            let d = ""
            for (let i = 0; i <= steps; ++i) {
                const x = padX + ((splitX - padX) * i) / steps
                const phase = ((x - padX) / wavyRoot.wavelength) * Math.PI * 2.0
                const y = midY + Math.sin(phase) * wavyRoot.amplitude
                d += (i === 0 ? "M " : " L ") + x.toFixed(1) + " " + y.toFixed(1)
            }
            return d
        }

        function buildTrackPath(w, h, val) {
            if (w <= 8 || h <= 2) return ""
            const padX = 3
            const usableW = Math.max(1, w - padX * 2)
            const splitX = padX + usableW * val
            const startX = val > 0.005 ? Math.min(w - padX - 6, splitX + 6) : padX
            const endX = w - padX - 5
            if (startX >= endX) return ""
            const midY = (h * 0.5).toFixed(1)
            return "M " + startX.toFixed(1) + " " + midY + " L " + endX.toFixed(1) + " " + midY
        }

        Shape {
            anchors.fill: parent
            preferredRendererType: controller.hardwareAccelerated ? Shape.CurveRenderer : Shape.GeometryRenderer

            ShapePath {
                strokeColor: wavyRoot.trackColor
                strokeWidth: 2.6
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathSvg { path: wavyRoot.buildTrackPath(wavyRoot.width, wavyRoot.height, wavyRoot.clamped) }
            }

            ShapePath {
                strokeColor: wavyRoot.activeColor
                strokeWidth: 2.8
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: wavyRoot.buildWavePath(wavyRoot.width, wavyRoot.height, wavyRoot.clamped) }
            }
        }

        Rectangle {
            visible: wavyRoot.clamped < 0.98 && wavyRoot.width > 12
            width: 4
            height: 4
            radius: 2
            x: Math.max(0, wavyRoot.width - 6)
            y: Math.floor((wavyRoot.height - 4) / 2)
            color: wavyRoot.activeColor
        }
    }

    component NetScallopedFab: Item {
        id: scallopedFab
        property bool active: false
        property bool running: false
        property bool busy: false
        property string caption: ""
        property string iconOverride: ""
        property color accentColor: theme.accentFill
        property color idleColor: theme.accentSoft
        property color idleFillColor: "transparent"
        property color idleHoverColor: "transparent"
        property color iconColor: theme.accentText
        property color idleIconColor: theme.accent
        signal clicked()

        readonly property bool isOn: active || running
        readonly property bool isMeshAccent: accentColor == theme.meshAccent
        readonly property bool hasCaption: caption.length > 0
        readonly property real cookieDiameter: hasCaption
            ? Math.max(52, Math.min(64, width, height - 20))
            : Math.min(64, width, height)

        implicitWidth: 78
        implicitHeight: hasCaption ? 86 : 64

        readonly property string cookie9Svg: "M 97.40 50.00 C 97.40 52.49 94.20 55.27 92.35 57.47 C 90.49 59.67 87.12 60.86 86.27 63.20 C 85.42 65.54 87.23 68.62 87.24 71.50 C 87.25 74.38 87.91 78.56 86.31 80.47 C 84.71 82.37 80.47 82.45 77.64 82.94 C 74.80 83.43 71.46 82.18 69.30 83.43 C 67.14 84.67 66.55 88.20 64.71 90.41 C 62.86 92.62 60.68 96.25 58.23 96.68 C 55.78 97.11 52.49 94.44 50.00 93.00 C 47.51 91.56 45.75 88.45 43.30 88.01 C 40.85 87.58 38.13 89.90 35.29 90.41 C 32.46 90.91 28.46 92.29 26.30 91.05 C 24.14 89.81 23.34 85.65 22.36 82.94 C 21.38 80.23 22.03 76.72 20.43 74.81 C 18.83 72.90 15.26 72.93 12.76 71.50 C 10.27 70.07 6.31 68.55 5.46 66.21 C 4.61 63.87 6.66 60.17 7.65 57.47 C 8.64 54.76 11.40 52.49 11.40 50.00 C 11.40 47.51 8.64 45.24 7.65 42.53 C 6.66 39.83 4.61 36.13 5.46 33.79 C 6.31 31.45 10.27 29.93 12.76 28.50 C 15.26 27.07 18.83 27.10 20.43 25.19 C 22.03 23.28 21.38 19.77 22.36 17.06 C 23.34 14.35 24.14 10.19 26.30 8.95 C 28.46 7.71 32.46 9.09 35.29 9.59 C 38.13 10.10 40.85 12.42 43.30 11.99 C 45.75 11.55 47.51 8.44 50.00 7.00 C 52.49 5.56 55.78 2.89 58.23 3.32 C 60.68 3.75 62.86 7.38 64.71 9.59 C 66.55 11.80 67.14 15.33 69.30 16.57 C 71.46 17.82 74.80 16.57 77.64 17.06 C 80.47 17.55 84.71 17.63 86.31 19.53 C 87.91 21.44 87.25 25.62 87.24 28.50 C 87.23 31.38 85.42 34.46 86.27 36.80 C 87.12 39.14 90.49 40.33 92.35 42.53 C 94.20 44.73 97.40 47.51 97.40 50.00 Z"

        // Crisp opaque soft-solid fill (strokeWidth permanently 0, no semi-transparent washout)
        readonly property color resolvedIdleFill: idleFillColor.a > 0.01
            ? idleFillColor
            : (isMeshAccent
                ? (theme.dark ? "#143A37" : "#DCF4F0")
                : (theme.dark ? "#1C3159" : "#E3EEFF"))
        readonly property color resolvedIdleHover: idleHoverColor.a > 0.01
            ? idleHoverColor
            : (isMeshAccent
                ? (theme.dark ? "#1B4D49" : "#C9ECE6")
                : (theme.dark ? "#254173" : "#D0E3FF"))
        readonly property color fillCol: !enabled
            ? theme.insetSurface
            : (isOn
                ? (fabMouse.containsMouse ? theme.withAlpha(accentColor, 0.88) : accentColor)
                : (fabMouse.containsMouse ? resolvedIdleHover : resolvedIdleFill))
        readonly property color effectiveIconCol: !enabled
            ? theme.faint
            : (isOn ? iconColor : idleIconColor)

        Column {
            anchors.centerIn: parent
            spacing: scallopedFab.hasCaption ? 4 : 0

            Item {
                id: cookieBox
                width: scallopedFab.cookieDiameter
                height: scallopedFab.cookieDiameter
                anchors.horizontalCenter: parent.horizontalCenter

                Shape {
                    width: 100
                    height: 100
                    preferredRendererType: Shape.GeometryRenderer
                    antialiasing: true
                    transform: Scale {
                        origin.x: 0
                        origin.y: 0
                        xScale: cookieBox.width / 100.0
                        yScale: cookieBox.height / 100.0
                    }

                    ShapePath {
                        strokeColor: "transparent"
                        strokeWidth: 0
                        fillColor: scallopedFab.fillCol
                        PathSvg { path: scallopedFab.cookie9Svg }
                    }
                }

                NetIcon {
                    anchors.centerIn: parent
                    name: scallopedFab.busy
                        ? "more"
                        : (scallopedFab.iconOverride.length > 0
                            ? scallopedFab.iconOverride
                            : (scallopedFab.isOn ? "pause" : "play"))
                    filled: true
                    size: Math.round(cookieBox.width * 0.36)
                    color: scallopedFab.effectiveIconCol
                }
            }

            Text {
                visible: scallopedFab.hasCaption
                anchors.horizontalCenter: parent.horizontalCenter
                text: scallopedFab.caption
                color: !scallopedFab.enabled
                    ? theme.faint
                    : (scallopedFab.isOn || fabMouse.containsMouse ? scallopedFab.accentColor : theme.subtext)
                font.pixelSize: theme.fontSizeCaption
                font.weight: Font.Bold
            }
        }

        MouseArea {
            id: fabMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: scallopedFab.enabled && !scallopedFab.busy ? Qt.PointingHandCursor : Qt.ArrowCursor
            enabled: scallopedFab.enabled && !scallopedFab.busy
            onClicked: scallopedFab.clicked()
        }
    }

    component NetStringListEditor: ColumnLayout {
        id: netListEd
        property string title: ""
        property var items: []
        property string placeholder: ""
        property string placeholderText: ""
        property string addLabel: "添加"
        property string addButtonText: ""
        property string emptyHint: "暂无条目"
        property var presets: []
        property bool monoItems: true
        signal listEdited(var updatedList)

        readonly property string effectivePlaceholder: placeholder.length > 0 ? placeholder : placeholderText
        readonly property string effectiveAddLabel: addButtonText.length > 0 ? addButtonText : addLabel

        spacing: 6

        function addEntry(rawText) {
            const val = String(rawText || "").trim()
            if (val.length === 0) return
            const next = []
            const src = Array.isArray(items) ? items : []
            for (let i = 0; i < src.length; ++i) {
                const s = String(src[i])
                if (s === val) {
                    addField.text = ""
                    return
                }
                next.push(s)
            }
            next.push(val)
            addField.text = ""
            listEdited(next)
        }

        function removeAt(idx) {
            const next = []
            const src = Array.isArray(items) ? items : []
            for (let i = 0; i < src.length; ++i) {
                if (i !== idx) next.push(String(src[i]))
            }
            listEdited(next)
        }

        Text {
            visible: netListEd.title.length > 0
            text: netListEd.title
            color: theme.subtext
            font.pixelSize: theme.fontSizeSmall
            font.weight: Font.Bold
        }

        Rectangle {
            visible: !Array.isArray(netListEd.items) || netListEd.items.length === 0
            Layout.fillWidth: true
            implicitHeight: 34
            color: theme.cardSurface
            radius: theme.rounded ? 10 : 0
            border.width: 0

            Text {
                anchors.centerIn: parent
                text: netListEd.emptyHint
                color: theme.faint
                font.pixelSize: theme.fontSizeCaption
            }
        }

        ColumnLayout {
            visible: Array.isArray(netListEd.items) && netListEd.items.length > 0
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                model: Array.isArray(netListEd.items) ? netListEd.items : []
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    implicitHeight: 36
                    color: theme.cardSurface
                    radius: theme.rounded ? 10 : 0
                    border.width: 0

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 6
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            text: String(modelData)
                            color: theme.text
                            font.pixelSize: theme.fontSizeSmall
                            font.family: netListEd.monoItems ? "Consolas" : Qt.application.font.family
                            elide: Text.ElideMiddle
                        }

                        NetIconButton {
                            iconName: "trash"
                            iconSize: 14
                            compact: true
                            dangerStyle: true
                            tooltipText: "删除"
                            onClicked: netListEd.removeAt(index)
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            NetTextField {
                id: addField
                Layout.fillWidth: true
                monoFont: netListEd.monoItems
                placeholderText: netListEd.effectivePlaceholder
                Keys.onReturnPressed: netListEd.addEntry(addField.text)
                Keys.onEnterPressed: netListEd.addEntry(addField.text)
            }

            NetButton {
                tonalStyle: true
                text: netListEd.effectiveAddLabel
                enabled: addField.text.trim().length > 0
                onClicked: netListEd.addEntry(addField.text)
            }
        }

        Flow {
            visible: Array.isArray(netListEd.presets) && netListEd.presets.length > 0
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: Array.isArray(netListEd.presets) ? netListEd.presets : []
                delegate: NetButton {
                    required property var modelData
                    compact: true
                    subtleStyle: true
                    text: "+ " + String(modelData)
                    onClicked: netListEd.addEntry(modelData)
                }
            }
        }
    }
}
