import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    spacing: Style.spacingS

    // Roon's "Show all channels" switch in the Procedural EQ header (channels and rules the Core marks hidden).
    ListRow {
        visible: !!root.showAllControl
        width: parent.width
        height: 56
        first: true
        last: true
        onClicked: Roon.muse("dspSet", { oid: root.showAllControl.oid, prop: "ShowAllChannels", value: !root.showAll })
        LineText { anchors.left: parent.left; anchors.right: showAllSw.left; anchors.verticalCenter: parent.verticalCenter; text: "Show all channels" }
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
        spacing: Style.spacingS
        LineText {
            width: parent.width - addBtn.width - Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            text: "Operations"
            font.pixelSize: Style.fontSizeMedium
            font.weight: Style.fontWeightMedium
            color: Style.primary
        }
        LoomButton {
            id: addBtn
            variant: "tonal"
            iconName: "add"
            text: "Add operation"
            buttonHeight: Style.buttonHeightXS
            anchors.verticalCenter: parent.verticalCenter
            onClicked: addMenu.open()
            ActionMenu {
                id: addMenu
                y: parent.height + 2
                x: parent.width - width
                items: (root.item ? root.item.addFilterTypes || [] : []).map(t => ({ text: t.label, action: t.value }))
                onTriggered: a => Roon.muse("dspPeqAddFilter", { oid: root.item.subOid, type: a })
            }
        }
    }
    EmptyState { compact: true; visible: root.filters.length === 0; width: parent.width; icon: "equalizer"; text: "You have no filters. Add filters by tapping below." }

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
            radius: Style.cornerRadiusL
            color: Style.hostChipSurface
            Column {
                id: cardCol
                width: parent.width
                Item {
                    width: parent.width
                    height: 56
                    StateLayer {
                        id: headMouse
                        anchors.fill: parent
                        onClicked: { const o = Object.assign({}, root.opened); o[card.f.oid] = !card.open; root.opened = o; }
                    }
                    // Roon's drag handle (peq_filterlist): drop it to move the operation, one dspPeqMoveFilter per place.
                    DIcon {
                        id: grip
                        visible: root.filters.length > 1
                        width: visible ? Style.iconSizeMedium : 0
                        anchors.left: parent.left
                        anchors.leftMargin: visible ? Style.spacingS : 0
                        anchors.verticalCenter: parent.verticalCenter
                        name: "drag_indicator"
                        size: Style.iconSizeMedium
                        color: Style.onSurfaceVariant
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
                    DIcon { id: chev; size: Style.iconSize; color: Style.onSurfaceVariant; anchors.left: grip.right; anchors.leftMargin: Style.spacingS; anchors.verticalCenter: parent.verticalCenter; name: card.open ? "expand_less" : "expand_more" }
                    LineText {
                        anchors.left: chev.right
                        anchors.leftMargin: Style.spacingS
                        anchors.right: ctrls.left
                        anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        text: card.f.title || card.f.kind
                        font.pixelSize: Style.fontSizeLarge
                        opacity: card.f.enabled ? 1 : 0.55
                    }
                    Row {
                        id: ctrls
                        anchors.right: parent.right
                        anchors.rightMargin: Style.spacingXS
                        anchors.verticalCenter: parent.verticalCenter
                        DToggle {
                            anchors.verticalCenter: parent.verticalCenter
                            checked: !!card.f.enabled
                            onToggled: on => Roon.muse("dspSet", { oid: card.f.oid, prop: "IsEnabled", value: on })
                        }
                        LoomIconButton {
                            id: more
                            iconName: "more_vert"
                            tooltipText: "More"
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: rowMenu.open()
                            ActionMenu {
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
                    padding: Style.spacingL
                    spacing: Style.spacingM
                    ParametricEqEditor {
                        width: parent.width - Style.spacingL * 2
                        spec: card.f.spec
                        eqOid: card.f.subOid
                        presetMenu: false
                    }
                    ChannelPicker { width: parent.width - Style.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: sosComp
                Column {
                    width: card.width
                    padding: Style.spacingL
                    spacing: Style.spacingS
                    Flow {
                        width: parent.width - Style.spacingL * 2
                        spacing: Style.spacingM
                        Repeater {
                            model: ["A1", "A2", "B0", "B1", "B2"]
                            delegate: Column {
                                required property string modelData
                                spacing: 2
                                LineText { text: modelData; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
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
                    ChannelPicker { width: parent.width - Style.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: gainComp
                Column {
                    width: card.width
                    padding: Style.spacingL
                    spacing: Style.spacingM
                    Row {
                        spacing: Style.spacingM
                        LineText { text: "Volume"; anchors.verticalCenter: parent.verticalCenter }
                        NumberField {
                            from: -60; to: 24; step: 0.5; decimals: 1; unit: "dB"
                            value: card.f.gainDb === undefined || card.f.gainDb === null ? 0 : card.f.gainDb
                            onCommit: v => Roon.muse("dspSet", { oid: card.f.subOid, prop: "GainDb", value: v })
                        }
                    }
                    ChannelPicker { width: parent.width - Style.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: chOnlyComp
                Column {
                    width: card.width
                    padding: Style.spacingL
                    spacing: Style.spacingS
                    ChannelPicker { width: parent.width - Style.spacingL * 2; channels: card.f.channels; showAll: root.showAll }
                }
            }
            Component {
                id: delayComp
                Column {
                    width: card.width
                    padding: Style.spacingL
                    spacing: Style.spacingS
                    Repeater {
                        model: (card.f.rules || []).filter(r => root.showAll || !r.hidden)
                        delegate: Row {
                            required property var modelData
                            required property int index
                            width: parent.width - Style.spacingL * 2
                            spacing: Style.spacingM
                            LineText { width: parent.width - 148 - Style.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData.name || ("Channel " + (index + 1)) }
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
                    padding: Style.spacingL
                    spacing: Style.spacingS
                    LineText { text: "Mixing rules"; font.weight: Style.fontWeightMedium; color: Style.primary }
                    // Roon's rule row: Input channel, Output channel ("<n>: <name>"), Gain (dB), Invert phase, ⋮ Remove.
                    Repeater {
                        model: (card.f.rules || []).filter(r => root.showAll || !r.hidden)
                        delegate: Flow {
                            id: rule
                            required property var modelData
                            readonly property var chans: card.f.allChannels || []
                            readonly property var chanOptions: chans.map((c, i) => ({ value: i, label: root.chLabel(c) }))
                            function idxOf(c) { return c ? chans.findIndex(x => x.channel === c.channel) : -1; }
                            width: remix.width - Style.spacingL * 2
                            spacing: Style.spacingM
                            Column {
                                spacing: 2
                                LineText { text: "Input channel"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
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
                                LineText { text: "Output channel"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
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
                                LineText { text: "Gain (dB)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                NumberField {
                                    from: -60; to: 24; step: 0.5; decimals: 1; unit: "dB"
                                    value: rule.modelData.gainDb === null || rule.modelData.gainDb === undefined ? 0 : rule.modelData.gainDb
                                    onCommit: v => Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "GainDb", value: v })
                                }
                            }
                            Column {
                                spacing: 2
                                LineText { text: "Invert phase"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                                DToggle {
                                    checked: !!rule.modelData.invertPhase
                                    onToggled: on => Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "InvertPhase", value: on })
                                }
                            }
                            LoomIconButton {
                                iconName: "more_vert"
                                tooltipText: "More"
                                onClicked: ruleMenu.open()
                                ActionMenu {
                                    id: ruleMenu
                                    y: parent.height + 2
                                    x: parent.width - width
                                    items: [{ text: "Remove", icon: "delete", action: "remove" }]
                                    onTriggered: a => Roon.muse("dspRemixRemoveRule", { oid: card.f.subOid, rule: rule.modelData.oid })
                                }
                            }
                        }
                    }
                    LoomButton {
                        variant: "tonal"
                        iconName: "add"
                        text: "Add mixing rule"
                        buttonHeight: Style.buttonHeightXS
                        onClicked: { ruleDialog.get().filter = card.f; ruleDialog.get().open(); }
                    }
                }
            }
        }
    }

    // "Add mixing rule": input channel, output channel, gain.
    Lazy {
        id: ruleDialog
        LoomDialog {
            id: ruleDialog
            property var filter
            property int inIdx: 0
            property int outIdx: 0
            property real gain: 0
            readonly property var chans: filter ? filter.allChannels || [] : []
            readonly property var chanOptions: chans.map((c, i) => ({ value: i, label: root.chLabel(c) }))
            heading: "Add mixing rule"
            onAboutToShow: { inIdx = 0; outIdx = 0; gain = 0; }
            LineText { text: "Input channel"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            ChoiceField { width: parent.width; options: ruleDialog.chanOptions; value: ruleDialog.inIdx; onChoose: v => ruleDialog.inIdx = v }
            LineText { text: "Output channel"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            ChoiceField { width: parent.width; options: ruleDialog.chanOptions; value: ruleDialog.outIdx; onChoose: v => ruleDialog.outIdx = v }
            LineText { text: "Gain (dB)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            NumberField { from: -60; to: 24; step: 0.5; decimals: 1; value: ruleDialog.gain; onCommit: v => ruleDialog.gain = v }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: ruleDialog.close() },
                LoomButton {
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
}
