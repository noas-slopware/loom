import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami
import "EqMath.js" as EqMath

// Roon's parametric EQ: the response graph with a dot per band, the band list, the chosen band's
// type / frequency / gain / Q / slope, Add band, remove (with Roon's confirm), the pre-gain and
// the EQ presets menu (load, Save EQ as, rename, delete). Every edit sends the whole spec:
// dspSetSpec {oid: specOid, spec, apply: true}. `spec` is { gainDb, yMinDb, yMaxDb, bands }.
ColumnLayout {
    id: root
    property var spec: ({ bands: [] })
    property string specOid: ""
    property var eqPresets: []
    property var dlg: null
    property int selected: 0
    property var draft: null
    property bool moved: false           // a drag actually changed a band (a plain tap only selects)
    readonly property var cur: draft || spec || ({ bands: [] })
    readonly property var bands: cur.bands || []
    readonly property real range: cur.yMaxDb !== null && cur.yMaxDb !== undefined ? Number(cur.yMaxDb) : 12
    readonly property var band: bands[selected] || null
    readonly property var ranges: [3, 6, 12, 24]

    spacing: Kirigami.Units.largeSpacing
    onSpecChanged: draft = null

    function clone(s) { return JSON.parse(JSON.stringify(s || { bands: [] })); }
    function send(s) {
        root.draft = s;
        Roon.muse("dspSetSpec", { oid: root.specOid, spec: s, apply: true });
    }
    function editBand(i, patch) {
        const s = clone(root.cur);
        s.bands[i] = Object.assign({}, s.bands[i], patch);
        send(s);
    }
    function addBand() {
        const s = clone(root.cur);
        s.bands.push(EqMath.defaults("equalize_frequency", 1000));
        root.selected = s.bands.length - 1;
        send(s);
    }
    function removeBand(i) {
        const s = clone(root.cur);
        s.bands.splice(i, 1);
        root.selected = Math.max(0, Math.min(root.selected, s.bands.length - 1));
        send(s);
    }
    function zoom(dir) {
        let k = ranges.indexOf(root.range);
        if (k < 0) k = 2;
        const r = ranges[Math.max(0, Math.min(ranges.length - 1, k + dir))];
        const s = clone(root.cur);
        s.yMinDb = -r;
        s.yMaxDb = r;
        send(s);
    }
    function slopeLabel(o) { return (o * 6) + " dB/Octave"; }

    // ---- toolbar: zoom and the EQ presets menu
    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            text: "Frequency response"
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Controls.ToolButton {
            icon.name: "zoom-out"
            text: "Zoom out"
            display: Controls.AbstractButton.IconOnly
            enabled: root.range < 24
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: text
            onClicked: root.zoom(1)
        }
        Controls.ToolButton {
            icon.name: "zoom-in"
            text: "Zoom in"
            display: Controls.AbstractButton.IconOnly
            enabled: root.range > 3
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: text
            onClicked: root.zoom(-1)
        }
        Controls.ToolButton {
            id: eqMenuBtn
            icon.name: "document-save"
            text: "Save/load EQ"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: text
            onClicked: eqMenu.popup(eqMenuBtn, 0, eqMenuBtn.height)
            Controls.Menu {
                id: eqMenu
                Controls.MenuItem { text: "Load EQ"; enabled: false }
                Repeater {
                    model: root.eqPresets || []
                    delegate: Controls.MenuItem {
                        required property var modelData
                        text: modelData.name || ""
                        icon.name: "document-open"
                        onTriggered: Roon.muse("dspEqLoadPreset", { oid: root.specOid, preset: modelData.oid })
                    }
                }
                Controls.MenuItem { text: "You don't have any saved EQs"; enabled: false; visible: (root.eqPresets || []).length === 0; height: visible ? implicitHeight : 0 }
                Controls.MenuSeparator {}
                Controls.MenuItem {
                    text: "Save EQ as…"
                    icon.name: "document-save-as"
                    onTriggered: root.dlg.askName("Save EQ", "EQ name", "", "Save", name => Roon.muse("dspEqSavePreset", { oid: root.specOid, name: name }))
                }
                Controls.MenuItem {
                    text: "Rename or delete EQ…"
                    icon.name: "document-edit"
                    enabled: (root.eqPresets || []).length > 0
                    onTriggered: eqManage.open()
                }
            }
        }
    }

    EqGraph {
        id: graph
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(Kirigami.Units.gridUnit * 12, Math.min(Kirigami.Units.gridUnit * 18, width * 0.5))
        bands: root.bands
        preGain: Number(root.cur.gainDb) || 0
        range: root.range
        selected: root.selected
        onBandSelected: i => root.selected = i
        onBandDragged: (i, f, g) => {
            const s = root.clone(root.cur);
            s.bands[i].frequency = f;
            if (EqMath.typeInfo(s.bands[i].type).gain)
                s.bands[i].gainDb = g;
            root.draft = s;
            root.moved = true;
        }
        onBandReleased: i => {
            if (root.moved && root.draft)
                root.send(root.draft);
            root.moved = false;
        }
    }

    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        DspNumber {
            label: "Pre-gain"
            value: Number(root.cur.gainDb) || 0
            from: EqMath.MIN_PRE
            to: EqMath.MAX_PRE
            stepSize: 0.1
            unit: "dB"
            onCommitted: v => { const s = root.clone(root.cur); s.gainDb = v; root.send(s); }
        }
    }

    // ---- bands
    RowLayout {
        Layout.fillWidth: true
        Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Bands" }
        Controls.Button {
            text: "Add band"
            icon.name: "list-add"
            onClicked: root.addBand()
        }
    }
    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        visible: root.bands.length > 0
        Repeater {
            model: root.bands
            delegate: ColumnLayout {
                id: br
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: br.index > 0 }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    highlighted: root.selected === br.index
                    onClicked: root.selected = br.index
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Rectangle {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 1.2
                            Layout.preferredHeight: Layout.preferredWidth
                            radius: width / 2
                            color: br.modelData.enabled ? graph.bandColors[br.index % graph.bandColors.length] : "transparent"
                            border.width: 2
                            border.color: graph.bandColors[br.index % graph.bandColors.length]
                            Controls.Label { anchors.centerIn: parent; text: br.index + 1; font.pixelSize: parent.height * 0.6; color: br.modelData.enabled ? "white" : Kirigami.Theme.textColor }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                text: "Band " + (br.index + 1) + " · " + EqMath.typeInfo(br.modelData.type).label
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                                elide: Text.ElideRight
                                text: {
                                    const t = EqMath.typeInfo(br.modelData.type), p = [EqMath.freqText(br.modelData.frequency)];
                                    if (t.gain) p.push((br.modelData.gainDb > 0 ? "+" : "") + Number(br.modelData.gainDb || 0).toFixed(1) + " dB");
                                    if (t.q) p.push("Q " + Number(br.modelData.q || 1).toFixed(2));
                                    if (t.slope) p.push(root.slopeLabel(br.modelData.order || 1));
                                    return p.join(" · ");
                                }
                            }
                        }
                        Controls.Switch {
                            checked: !!br.modelData.enabled
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: checked ? "Disable band" : "Enable band"
                            onToggled: root.editBand(br.index, { enabled: checked })
                        }
                    }
                }
            }
        }
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.bands.length === 0
        text: "This EQ has no bands. Add one to start shaping the sound."
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }

    // ---- the chosen band
    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        visible: !!root.band
        FormCard.FormComboBoxDelegate {
            text: "Type"
            description: root.band && root.band.type === "equalize_frequency"
                         ? "Adjust the loudness of a specific frequency. Sometimes referred to as \"Parametric\" or \"Presence\" filters." : ""
            model: EqMath.TYPES
            textRole: "label"
            valueRole: "value"
            currentIndex: root.band ? Math.max(0, EqMath.TYPES.findIndex(t => t.value === root.band.type)) : 0
            onActivated: i => root.editBand(root.selected, EqMath.retype(root.band, EqMath.TYPES[i].value))
        }
        FormCard.FormDelegateSeparator {}
        DspNumber {
            label: "Frequency"
            value: root.band ? Number(root.band.frequency) || 1000 : 1000
            from: EqMath.MIN_F
            to: EqMath.MAX_F
            stepSize: 0.1
            logScale: true
            unit: "Hz"
            onCommitted: v => root.editBand(root.selected, { frequency: v })
        }
        FormCard.FormDelegateSeparator { visible: !!root.band && EqMath.typeInfo(root.band.type).gain }
        DspNumber {
            visible: !!root.band && EqMath.typeInfo(root.band.type).gain
            label: "Gain"
            value: root.band ? Number(root.band.gainDb) || 0 : 0
            from: EqMath.MIN_G
            to: EqMath.MAX_G
            stepSize: 0.1
            unit: "dB"
            onCommitted: v => root.editBand(root.selected, { gainDb: v })
        }
        FormCard.FormDelegateSeparator { visible: !!root.band && EqMath.typeInfo(root.band.type).q }
        DspNumber {
            visible: !!root.band && EqMath.typeInfo(root.band.type).q
            label: "Q"
            value: root.band ? Number(root.band.q) || 1 : 1
            from: EqMath.MIN_Q
            to: EqMath.MAX_Q
            stepSize: 0.01
            logScale: true
            onCommitted: v => root.editBand(root.selected, { q: v })
        }
        FormCard.FormDelegateSeparator { visible: !!root.band && EqMath.typeInfo(root.band.type).slope }
        FormCard.FormComboBoxDelegate {
            visible: !!root.band && EqMath.typeInfo(root.band.type).slope
            text: "Slope"
            model: [1, 2, 3, 4, 5, 6].map(o => ({ value: o, label: root.slopeLabel(o) }))
            textRole: "label"
            valueRole: "value"
            currentIndex: root.band ? Math.max(0, Math.min(5, (Number(root.band.order) || 1) - 1)) : 0
            onActivated: i => root.editBand(root.selected, { order: i + 1 })
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Remove band"
            icon.name: "edit-delete"
            onClicked: root.dlg.confirm("Remove band?", "Are you sure you want to remove this band? All changes to this band will be lost.", "Remove", () => root.removeBand(root.selected))
        }
    }

    // ---- EQ presets: rename or delete
    Kirigami.Dialog {
        id: eqManage
        title: "EQ presets"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: 0
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: 0
            Repeater {
                model: root.eqPresets || []
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name || ""
                    icon.name: "document-edit"
                    onClicked: {
                        const p = modelData;
                        eqManage.close();
                        root.dlg.askName("Rename EQ", "EQ name", p.name || "", "Rename",
                            name => Roon.muse("dspEqRenamePreset", { oid: p.oid, name: name }),
                            "Delete",
                            () => root.dlg.confirm("Delete preset?", "Are you sure you want to delete this preset? This can't be undone", "Delete", () => Roon.muse("dspEqDeletePreset", { oid: p.oid })));
                    }
                }
            }
        }
    }
}
