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
    function addBand(type) {
        const s = clone(root.cur);
        s.bands.push(EqMath.defaults(type || "equalize_frequency", 1000));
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
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            onClicked: root.zoom(1)
        }
        Controls.ToolButton {
            icon.name: "zoom-in"
            text: "Zoom in"
            display: Controls.AbstractButton.IconOnly
            enabled: root.range > 3
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            onClicked: root.zoom(-1)
        }
        Controls.ToolButton {
            id: eqMenuBtn
            icon.name: "document-save"
            text: "Save/load EQ"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            onClicked: eqMenu.popup(eqMenuBtn, 0, eqMenuBtn.height)
            // Roon's menu_parametric_equalizer: a row loads (no question), ⋮ renames or deletes, "Save EQ as..." at the foot.
            MusePresetMenu {
                id: eqMenu
                presets: root.eqPresets || []
                footerText: "Save EQ as..."
                emptyText: "You don't have any saved EQs"
                onLoad: p => Roon.muse("dspEqLoadPreset", { oid: root.specOid, preset: p.oid })
                onEdit: p => root.dlg.askPreset({ title: "Rename EQ", label: "EQ name", text: p.name, placeholder: "New preset name", self: p.name,
                                                  presets: root.eqPresets, onSave: name => Roon.muse("dspEqRenamePreset", { oid: p.oid, name: name }),
                                                  deleteText: "Delete",
                                                  onDelete: () => root.dlg.confirm("Delete preset?", "Are you sure you want to delete this preset? This can't be undone", "Delete",
                                                                                   () => Roon.muse("dspEqDeletePreset", { oid: p.oid })) })
                onFooter: root.dlg.askPreset({ title: "Save preset", label: "Preset name", presets: root.eqPresets,
                                               onSave: name => Roon.muse("dspEqSavePreset", { oid: root.specOid, name: name }) })
            }
        }
    }
    // Screenshot hooks (through MusePage): the EQ menu and the type picker.
    function shotEqMenu() { eqMenu.popup(eqMenuBtn, 0, eqMenuBtn.height); }
    function shotTypePicker() { typePicker.pick(-1); }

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
            onClicked: typePicker.pick(-1)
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
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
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
        text: "Tap above to add a band."
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }

    // ---- the chosen band
    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        visible: !!root.band
        FormCard.FormButtonDelegate {
            text: "Type"
            description: root.band ? EqMath.typeInfo(root.band.type).label : ""
            icon.name: "view-media-equalizer"
            onClicked: typePicker.pick(root.selected)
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

    // ---- Roon's band type picker (popup_filter_type_picker): a small response curve, the name and Roon's
    // description per type. pick(-1) adds a band of the chosen type; pick(i) changes band i's type.
    SheetDialog {
        id: typePicker
        property int target: -1
        function pick(i) { target = i; open(); }
        title: "Type"
        preferredWidth: Kirigami.Units.gridUnit * 28
        padding: 0
        standardButtons: Kirigami.Dialog.Cancel
        ColumnLayout {
            spacing: 0
            Repeater {
                model: EqMath.TYPES
                delegate: Controls.ItemDelegate {
                    id: tp
                    required property var modelData
                    readonly property bool current: typePicker.target >= 0 && !!root.bands[typePicker.target] && root.bands[typePicker.target].type === modelData.value
                    Layout.fillWidth: true
                    highlighted: current
                    onClicked: {
                        typePicker.close();
                        if (typePicker.target < 0) root.addBand(tp.modelData.value);
                        else root.editBand(typePicker.target, EqMath.retype(root.bands[typePicker.target], tp.modelData.value));
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Canvas {
                            id: pic
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.2
                            Layout.alignment: Qt.AlignTop
                            readonly property color ink: Kirigami.Theme.highlightColor
                            readonly property color base: Kirigami.Theme.disabledTextColor
                            onInkChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d");
                                ctx.reset();
                                const b = EqMath.defaults(tp.modelData.value, 1000);
                                if (tp.modelData.gain) b.gainDb = 9;
                                if (tp.modelData.slope) b.order = 2;
                                const yFor = db => height / 2 - db / 13 * (height / 2 - 2);
                                ctx.strokeStyle = base; ctx.lineWidth = 1;
                                ctx.beginPath(); ctx.moveTo(0, height / 2); ctx.lineTo(width, height / 2); ctx.stroke();
                                ctx.strokeStyle = ink; ctx.lineWidth = 2;
                                ctx.beginPath();
                                for (let x = 0; x <= width; x += 2) {
                                    const f = EqMath.MIN_F * Math.exp(x / width * Math.log(EqMath.MAX_F / EqMath.MIN_F));
                                    const y = yFor(Math.max(-13, Math.min(13, EqMath.bandDb(b, f))));
                                    if (x === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
                                }
                                ctx.stroke();
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: tp.modelData.label; font.weight: Font.DemiBold }
                            Controls.Label {
                                Layout.fillWidth: true
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 20   // wrap here, not widen the dialog
                                text: tp.modelData.desc
                                wrapMode: Text.Wrap
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }
                    }
                }
            }
        }
    }
}
