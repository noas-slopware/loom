import QtQuick
import Loom

// Roon's procedural EQ: a list of operations (parametric EQ, generic IIR filter, mute channels,
// volume, delay, mix, invert phase), each with enable, move and remove, and per kind its own
// editor. `item` is the filter row of zoneDsp.items; `oid` for the calls is its subOid.
Column {
    id: root
    property var item
    property var eqPresets: []
    readonly property var filters: item ? item.filters || [] : []
    readonly property var showAllControl: {
        for (const c of (item ? item.controls || [] : []))
            if (c.prop === "ShowAllChannels")
                return c;
        return null;
    }
    readonly property bool showAll: !!showAllControl && !!showAllControl.value
    function chLabel(c) { return c ? (c.channel + 1) + ": " + (c.name || "Channel " + (c.channel + 1)) : ""; }
    // Operations folded open by their header; the first one starts open.
    property var opened: ({})
    property bool openAll: false
    function isOpen(f, i) { return opened[f.oid] === undefined ? (openAll || i === 0) : opened[f.oid]; }
    function chName(c) { return c.name || ("Channel " + (c.channel + 1)); }
    spacing: Ui.spacingS

    // Roon's "Show all channels" switch in the Procedural EQ header (channels and rules the Core marks hidden).
    ListRow {
        visible: !!root.showAllControl
        width: parent.width
        height: 56
        first: true
        last: true
        restColor: Theme.surfaceContainerLow
        onClicked: Roon.muse("dspSet", { oid: root.showAllControl.oid, prop: "ShowAllChannels", value: !root.showAll })
        StyledText { anchors.left: parent.left; anchors.right: showAllSw.left; anchors.verticalCenter: parent.verticalCenter; text: "Show all channels" }
        DToggle {
            id: showAllSw
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            checked: root.showAll
            onToggled: on => Roon.muse("dspSet", { oid: root.showAllControl.oid, prop: "ShowAllChannels", value: on })
        }
    }
    Row {
        width: parent.width
        spacing: Ui.spacingS
        StyledText {
            width: parent.width - addBtn.width - Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            text: "Operations"
            font.pixelSize: Ui.fontSizeMedium
            font.weight: Ui.fontWeightMedium
            color: Theme.primary
        }
        DButton {
            id: addBtn
            variant: "tonal"
            iconName: "add"
            text: "Add operation"
            buttonHeight: Ui.buttonHeightXS
            anchors.verticalCenter: parent.verticalCenter
            onClicked: addMenu.open()
            DMenu {
                id: addMenu
                y: parent.height + 2
                x: parent.width - width
                items: (root.item ? root.item.addFilterTypes || [] : []).map(t => ({ text: t.label, action: t.value }))
                onTriggered: a => Roon.muse("dspPeqAddFilter", { oid: root.item.subOid, type: a })
            }
        }
    }
    StyledText {
        visible: root.filters.length === 0
        width: parent.width
        text: "You have no filters. Add filters by tapping below."
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    Repeater {
        model: root.filters
        delegate: Rectangle {
            id: card
            required property var modelData
            required property int index
            readonly property var f: modelData
            readonly property bool open: root.isOpen(f, index)
            width: root.width
            height: cardCol.implicitHeight
            radius: Theme.radius("l")
            color: Theme.surfaceContainerLow
            Column {
                id: cardCol
                width: parent.width
                Item {
                    width: parent.width
                    height: 56
                    StateLayer { hovered: headMouse.containsMouse; pressed: headMouse.pressed }
                    MouseArea {
                        id: headMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { const o = Object.assign({}, root.opened); o[card.f.oid] = !card.open; root.opened = o; }
                    }
                    // Roon's drag handle (peq_filterlist): drop it to move the operation, one dspPeqMoveFilter per place.
                    DIcon {
                        id: grip
                        visible: root.filters.length > 1
                        width: visible ? Ui.iconSizeMedium : 0
                        anchors.left: parent.left
                        anchors.leftMargin: visible ? Ui.spacingS : 0
                        anchors.verticalCenter: parent.verticalCenter
                        name: "drag_indicator"
                        size: Ui.iconSizeMedium
                        color: Theme.onSurfaceVariant
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -6
                            cursorShape: Qt.SizeVerCursor
                            drag.target: card
                            drag.axis: Drag.YAxis
                            property real startY: 0
                            onPressed: { startY = card.y; card.z = 10; }
                            onReleased: {
                                const dy = card.y - startY;
                                card.y = startY;
                                card.z = 0;
                                const steps = Math.round(dy / (card.height + root.spacing));
                                const to = Math.max(0, Math.min(root.filters.length - 1, card.index + steps));
                                for (let k = 0; k < Math.abs(to - card.index); k++)
                                    Roon.muse("dspPeqMoveFilter", { oid: root.item.subOid, filter: card.f.oid, dir: to < card.index ? "up" : "down" });
                            }
                        }
                    }
                    DIcon { id: chev; anchors.left: grip.right; anchors.leftMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; name: card.open ? "expand_less" : "expand_more" }
                    StyledText {
                        anchors.left: chev.right
                        anchors.leftMargin: Ui.spacingS
                        anchors.right: ctrls.left
                        anchors.rightMargin: Ui.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        text: card.f.title || card.f.kind
                        font.pixelSize: Ui.fontSizeLarge
                        opacity: card.f.enabled ? 1 : 0.55
                    }
                    Row {
                        id: ctrls
                        anchors.right: parent.right
                        anchors.rightMargin: Ui.spacingXS
                        anchors.verticalCenter: parent.verticalCenter
                        DToggle {
                            anchors.verticalCenter: parent.verticalCenter
                            checked: !!card.f.enabled
                            onToggled: on => Roon.muse("dspSet", { oid: card.f.oid, prop: "IsEnabled", value: on })
                        }
                        DIconButton {
                            id: more
                            icon: "more_vert"
                            tooltip: "More"
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: rowMenu.open()
                            DMenu {
                                id: rowMenu
                                y: parent.height + 2
                                x: parent.width - width
                                items: [
                                    { text: "Move up", icon: "arrow_upward", action: "up", enabled: card.index > 0 },
                                    { text: "Move down", icon: "arrow_downward", action: "down", enabled: card.index < root.filters.length - 1 },
                                    { text: "Remove filter", icon: "delete", action: "remove" }
                                ]
                                onTriggered: a => {
                                    if (a === "remove") Roon.muse("dspPeqRemoveFilter", { oid: root.item.subOid, filter: card.f.oid });
                                    else Roon.muse("dspPeqMoveFilter", { oid: root.item.subOid, filter: card.f.oid, dir: a });
                                }
                            }
                        }
                    }
                }
                Loader {
                    id: body
                    active: card.open
                    width: parent.width
                    sourceComponent: {
                        switch (card.f.kind) {
                        case "parametricEq": return eqComp;
                        case "sos": return sosComp;
                        case "gain": return gainComp;
                        case "delay": return delayComp;
                        case "remix": return remixComp;
                        default: return chOnlyComp;
                        }
                    }
                }
            }
            // The operation bodies. `card` is the delegate; each body pads itself.
            Component {
                id: eqComp
                Column {
                    width: card.width
                    padding: Ui.spacingL
                    spacing: Ui.spacingM
                    ParametricEqEditor {
                        width: parent.width - Ui.spacingL * 2
                        spec: card.f.spec
                        eqOid: card.f.subOid
                        presetMenu: false
                    }
                    ChannelPicker { width: parent.width - Ui.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: sosComp
                Column {
                    width: card.width
                    padding: Ui.spacingL
                    spacing: Ui.spacingS
                    Flow {
                        width: parent.width - Ui.spacingL * 2
                        spacing: Ui.spacingM
                        Repeater {
                            model: ["A1", "A2", "B0", "B1", "B2"]
                            delegate: Column {
                                required property string modelData
                                spacing: 2
                                StyledText { text: modelData; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                NumberField {
                                    steppers: false
                                    width: 132
                                    from: -1e6; to: 1e6; step: 0.001; decimals: 6
                                    value: card.f[modelData] === undefined || card.f[modelData] === null ? 0 : card.f[modelData]
                                    onCommit: v => Roon.muse("dspSet", { oid: card.f.subOid, prop: modelData, value: v })
                                }
                            }
                        }
                    }
                    ChannelPicker { width: parent.width - Ui.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: gainComp
                Column {
                    width: card.width
                    padding: Ui.spacingL
                    spacing: Ui.spacingM
                    Row {
                        spacing: Ui.spacingM
                        StyledText { text: "Volume"; anchors.verticalCenter: parent.verticalCenter }
                        NumberField {
                            from: -60; to: 24; step: 0.5; decimals: 1; unit: "dB"
                            value: card.f.gainDb === undefined || card.f.gainDb === null ? 0 : card.f.gainDb
                            onCommit: v => Roon.muse("dspSet", { oid: card.f.subOid, prop: "GainDb", value: v })
                        }
                    }
                    ChannelPicker { width: parent.width - Ui.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: chOnlyComp
                Column {
                    width: card.width
                    padding: Ui.spacingL
                    spacing: Ui.spacingS
                    ChannelPicker { width: parent.width - Ui.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: delayComp
                Column {
                    width: card.width
                    padding: Ui.spacingL
                    spacing: Ui.spacingS
                    Repeater {
                        model: (card.f.rules || []).filter(r => root.showAll || !r.hidden)
                        delegate: Row {
                            required property var modelData
                            required property int index
                            width: parent.width - Ui.spacingL * 2
                            spacing: Ui.spacingM
                            StyledText { width: parent.width - 148 - Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData.name || ("Channel " + (index + 1)) }
                            NumberField {
                                from: 0; to: 10000; step: 0.1; decimals: 2; unit: "ms"
                                value: modelData.delayMs === null || modelData.delayMs === undefined ? 0 : modelData.delayMs
                                onCommit: v => Roon.muse("dspSet", { oid: modelData.oid, prop: "DelayMs", value: v })
                            }
                        }
                    }
                }
            }
            Component {
                id: remixComp
                Column {
                    id: remix
                    width: card.width
                    padding: Ui.spacingL
                    spacing: Ui.spacingS
                    StyledText { text: "Mixing rules"; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                    // Roon's rule row: Input channel, Output channel ("<n>: <name>"), Gain (dB), Invert phase, ⋮ Remove.
                    Repeater {
                        model: (card.f.rules || []).filter(r => root.showAll || !r.hidden)
                        delegate: Flow {
                            id: rule
                            required property var modelData
                            readonly property var chans: card.f.allChannels || []
                            readonly property var chanOptions: chans.map((c, i) => ({ value: i, label: root.chLabel(c) }))
                            function idxOf(c) { return c ? chans.findIndex(x => x.channel === c.channel) : -1; }
                            width: remix.width - Ui.spacingL * 2
                            spacing: Ui.spacingM
                            Column {
                                spacing: 2
                                StyledText { text: "Input channel"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                ChoiceField {
                                    fieldWidth: 170
                                    options: rule.chanOptions
                                    value: rule.idxOf(rule.modelData.inputChannel)
                                    placeholder: rule.modelData.input || ""
                                    onChoose: v => { const c = rule.chans[v]; Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "InputChannel", value: { name: c.name, channel: c.channel } }); }
                                }
                            }
                            Column {
                                spacing: 2
                                StyledText { text: "Output channel"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                ChoiceField {
                                    fieldWidth: 170
                                    options: rule.chanOptions
                                    value: rule.idxOf(rule.modelData.outputChannel)
                                    placeholder: rule.modelData.output || ""
                                    onChoose: v => { const c = rule.chans[v]; Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "OutputChannel", value: { name: c.name, channel: c.channel } }); }
                                }
                            }
                            Column {
                                spacing: 2
                                StyledText { text: "Gain (dB)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                NumberField {
                                    from: -60; to: 24; step: 0.5; decimals: 1; unit: "dB"
                                    value: rule.modelData.gainDb === null || rule.modelData.gainDb === undefined ? 0 : rule.modelData.gainDb
                                    onCommit: v => Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "GainDb", value: v })
                                }
                            }
                            Column {
                                spacing: 2
                                StyledText { text: "Invert phase"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                DToggle {
                                    checked: !!rule.modelData.invertPhase
                                    onToggled: on => Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "InvertPhase", value: on })
                                }
                            }
                            DIconButton {
                                icon: "more_vert"
                                tooltip: "More"
                                onClicked: ruleMenu.open()
                                DMenu {
                                    id: ruleMenu
                                    y: parent.height + 2
                                    x: parent.width - width
                                    items: [{ text: "Remove", icon: "delete", action: "remove" }]
                                    onTriggered: a => Roon.muse("dspRemixRemoveRule", { oid: card.f.subOid, rule: rule.modelData.oid })
                                }
                            }
                        }
                    }
                    DButton {
                        variant: "tonal"
                        iconName: "add"
                        text: "Add mixing rule"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: { ruleDialog.filter = card.f; ruleDialog.open(); }
                    }
                }
            }
        }
    }

    // "Add mixing rule": input channel, output channel, gain.
    DDialog {
        id: ruleDialog
        property var filter
        property int inIdx: 0
        property int outIdx: 0
        property real gain: 0
        readonly property var chans: filter ? filter.allChannels || [] : []
        readonly property var chanOptions: chans.map((c, i) => ({ value: i, label: root.chLabel(c) }))
        heading: "Add mixing rule"
        onAboutToShow: { inIdx = 0; outIdx = 0; gain = 0; }
        StyledText { text: "Input channel"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        ChoiceField { width: parent.width; options: ruleDialog.chanOptions; value: ruleDialog.inIdx; onChoose: v => ruleDialog.inIdx = v }
        StyledText { text: "Output channel"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        ChoiceField { width: parent.width; options: ruleDialog.chanOptions; value: ruleDialog.outIdx; onChoose: v => ruleDialog.outIdx = v }
        StyledText { text: "Gain (dB)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        NumberField { from: -60; to: 24; step: 0.5; decimals: 1; value: ruleDialog.gain; onCommit: v => ruleDialog.gain = v }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: ruleDialog.close() },
            DButton {
                variant: "filled"
                text: "Add"
                enabled: ruleDialog.chans.length > 0
                onClicked: {
                    const i = ruleDialog.chans[ruleDialog.inIdx], o = ruleDialog.chans[ruleDialog.outIdx];
                    Roon.muse("dspRemixAddRule", { oid: ruleDialog.filter.subOid, input: { name: i.name, channel: i.channel }, output: { name: o.name, channel: o.channel }, gainDb: ruleDialog.gain });
                    ruleDialog.close();
                }
            }
        ]
    }
}
