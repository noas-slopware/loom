import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's dialog_extension_settings: the extension's own settings layout (node-roon-api-settings) drawn with
// DMS widgets: groups (collapsible, "Untitled" when nameless, subtitle), dropdowns, integer and string
// fields, zone pickers and labels, with the extension's red error line per item. Save sends a dry run first
// (field errors come back in the layout), then the real save, which closes it; an item with
// `needs_feedback` asks the extension again on every change.
LoomDialog {
    id: root
    property string extOid: ""
    readonly property var ext: (Roon.extensions || []).find(e => String(e.oid) === extOid) || null
    readonly property var st: ext && ext.settings ? ext.settings : ({})
    readonly property var layout: st.settings && st.settings.layout ? st.settings.layout : []
    property var values: ({})
    property var folded: ({})
    property bool pendingReal: false
    heading: st.title || (ext ? ext.name || "" : "")
    dialogWidth: 520

    function openFor(oid) {
        extOid = String(oid);
        values = {};
        folded = {};
        pendingReal = false;
        Roon.muse("extensionSettingsOpen", { oid: extOid });
        open();
    }
    // The extension's own values, with the user's edits on top.
    function valueOf(key) {
        if (values[key] !== undefined) return values[key];
        const v = st.settings && st.settings.values ? st.settings.values[key] : undefined;
        return v;
    }
    function allValues() { return Object.assign({}, (st.settings && st.settings.values) || {}, values); }
    function setValue(item, v) {
        const m = Object.assign({}, values);
        m[item.setting] = v;
        values = m;
        if (item.needs_feedback) Roon.muse("extensionSettingsSave", { values: allValues(), dryRun: true, feedback: true });
    }
    function save() { pendingReal = true; Roon.muse("extensionSettingsSave", { values: allValues(), dryRun: true }); }
    onStChanged: {
        const r = st.result;
        if (!r || !pendingReal) return;
        if (r.ok && r.dryRun && !(st.settings && st.settings.has_error)) Roon.muse("extensionSettingsSave", { values: allValues() });
        else if (r.ok && !r.dryRun) { pendingReal = false; close(); }
        else pendingReal = false;
    }
    onClosed: Roon.muse("extensionSettingsClose")

    LineText { visible: !!st.version; text: st.version || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
    LoadingState { compact: true; visible: !!st.loading; width: parent.width }
    LineText { visible: !!(st.result && st.result.message); width: parent.width; text: st.result ? st.result.message || "" : ""; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }

    component ItemView: Column {
        id: iv
        property var item
        property int depth: 0
        width: parent ? parent.width : 0
        spacing: Style.spacingXS
        readonly property string type: item ? item.type || "" : ""
        LineText {
            visible: iv.type !== "group" && iv.type !== "label" && !!iv.item.title
            width: parent.width
            text: iv.item.title || ""
            font.pixelSize: Style.fontSizeSmall
            color: Style.onSurfaceVariant
        }
        LineText { visible: iv.type === "label"; width: parent.width; text: iv.item.title || ""; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        ChoiceField {
            visible: iv.type === "dropdown"
            fieldWidth: Math.min(320, parent.width)
            options: (iv.item.values || []).map(v => ({ value: v.value, label: v.title }))
            value: root.valueOf(iv.item.setting)
            onChoose: v => root.setValue(iv.item, v)
        }
        LoomTextField {
            visible: iv.type === "string" || iv.type === "integer"
            width: Math.min(320, parent.width)
            text: { const v = root.valueOf(iv.item.setting); return v === undefined || v === null ? "" : String(v); }
            inputMethodHints: iv.type === "integer" ? Qt.ImhDigitsOnly : Qt.ImhNone
            echoMode: (iv.item.subtype === "password") ? TextInput.Password : TextInput.Normal
            onEdited: {
                if (iv.type === "integer") {
                    let n = parseInt(text);
                    if (isNaN(n)) return;
                    if (iv.item.min !== undefined) n = Math.max(+iv.item.min, n);
                    if (iv.item.max !== undefined) n = Math.min(+iv.item.max, n);
                    root.setValue(iv.item, n);
                } else root.setValue(iv.item, text);
            }
        }
        ChoiceField {
            visible: iv.type === "zone"
            fieldWidth: Math.min(320, parent.width)
            options: (Roon.zones || []).map(z => ({ value: (z.outputs && z.outputs.length ? z.outputs[0].id : z.id), label: z.name }))
            value: { const v = root.valueOf(iv.item.setting); return v ? v.output_id : undefined; }
            placeholder: "Select zone"
            onChoose: v => { const z = (Roon.zones || []).find(z => (z.outputs && z.outputs.length ? z.outputs[0].id : z.id) === v); root.setValue(iv.item, { output_id: v, name: z ? z.name : "" }); }
        }
        LineText { visible: !!iv.item.error; width: parent.width; text: iv.item.error || ""; color: Style.error; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    }
    // A group: its title (Roon's "Untitled" without one), subtitle, +/- toggle when collapsable, then its items.
    component GroupView: Column {
        id: gv
        property var item
        width: parent ? parent.width : 0
        spacing: Style.spacingM
        Item {
            width: parent.width
            height: grpHead.implicitHeight + Style.spacingXS
            Column {
                id: grpHead
                width: parent.width - (grpToggle.visible ? grpToggle.width : 0)
                LineText { width: parent.width; text: gv.item.title || "Untitled"; font.weight: Style.fontWeightMedium; color: Style.primary }
                LineText { visible: !!gv.item.subtitle; width: parent.width; text: gv.item.subtitle || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
            LoomIconButton {
                id: grpToggle
                visible: !!gv.item.collapsable
                anchors.right: parent.right
                buttonSize: 32
                iconName: root.folded[gv.item.title || ""] ? "add" : "remove"
                tooltipText: root.folded[gv.item.title || ""] ? "Expand" : "Collapse"
                onClicked: { const m = Object.assign({}, root.folded); m[gv.item.title || ""] = !m[gv.item.title || ""]; root.folded = m; }
            }
        }
        Column {
            visible: !root.folded[gv.item.title || ""]
            width: parent.width - Style.spacingL
            x: Style.spacingL
            spacing: Style.spacingM
            Repeater {
                model: gv.item.items || []
                delegate: ItemView { required property var modelData; item: modelData }
            }
        }
    }
    Repeater {
        model: root.layout
        delegate: Loader {
            required property var modelData
            width: parent.width
            sourceComponent: modelData.type === "group" ? groupComp : leafComp
            Component { id: groupComp; GroupView { item: modelData } }
            Component { id: leafComp; ItemView { item: modelData } }
        }
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: root.pendingReal ? "Saving" : "Save"; enabled: !st.loading && !root.pendingReal; onClicked: root.save() }
    ]
}
