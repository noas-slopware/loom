import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One item of an extension's settings layout (see SettingsExtensionDialog): group, zone, dropdown, integer, string
// or label, with a red error line. A group draws its own items by instantiating this type again.
ColumnLayout {
    id: node
    property var spec: ({})
    property var dialog: null
    readonly property string kind: spec.type || ""
    readonly property string key: spec.setting || ""
    readonly property var current: node.dialog && node.key !== "" ? node.dialog.valueOf(node.key) : undefined
    // The dry run's error for this field comes with the layout (`error`); the user's edit clears it.
    property bool edited: false
    readonly property string error: !edited && spec.error ? String(spec.error) : ""
    property bool open: !(spec.collapsable && spec.collapsed)
    spacing: Kirigami.Units.smallSpacing

    function edit(v) {
        node.edited = true;
        node.dialog.setValue(node.key, v);
        // `needs_feedback`: ask the extension again with what is typed so far.
        if (node.spec.needs_feedback)
            Roon.muse("extensionSettingsSave", { values: node.dialog.allValues(), dryRun: true, feedback: { setting: node.key } });
    }

    // group: a heading with a +/- toggle when it collapses, its subtitle, the items indented under it.
    RowLayout {
        visible: node.kind === "group"
        Layout.fillWidth: true
        Controls.ToolButton {
            visible: !!node.spec.collapsable
            text: node.open ? "−" : "+"
            display: Controls.AbstractButton.TextOnly
            onClicked: node.open = !node.open
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Controls.Label { Layout.fillWidth: true; text: node.spec.title || "Untitled"; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
            Controls.Label {
                visible: !!node.spec.subtitle
                Layout.fillWidth: true
                text: node.spec.subtitle || ""
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
                wrapMode: Text.Wrap
            }
        }
    }
    ColumnLayout {
        visible: node.kind === "group" && node.open
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.gridUnit
        spacing: Kirigami.Units.largeSpacing
        Repeater {
            model: node.kind === "group" ? (node.spec.items || []) : []
            delegate: Loader {
                id: sub
                required property var modelData
                Layout.fillWidth: true
                source: "SettingsExtensionItem.qml"
                onLoaded: { sub.item.spec = sub.modelData; sub.item.dialog = node.dialog; }
            }
        }
    }

    // label
    Controls.Label {
        visible: node.kind === "label"
        Layout.fillWidth: true
        text: node.spec.title || ""
        wrapMode: Text.Wrap
    }

    // The field kinds share a title above the control.
    Controls.Label {
        visible: node.kind === "zone" || node.kind === "dropdown" || node.kind === "integer" || node.kind === "string"
        Layout.fillWidth: true
        text: node.spec.title || ""
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
    // zone picker: the zones Roon knows.
    Controls.ComboBox {
        id: zoneBox
        visible: node.kind === "zone"
        Layout.fillWidth: true
        model: Roon.zones
        textRole: "name"
        readonly property string wantId: node.current && typeof node.current === "object" ? String(node.current.output_id || node.current.zone_id || node.current.id || "") : ""
        readonly property string wantName: node.current && typeof node.current === "object" ? String(node.current.name || "") : ""
        currentIndex: {
            const zs = Roon.zones || [];
            const i = zs.findIndex(z => z.id === wantId || (wantName !== "" && z.name === wantName));
            return i;
        }
        displayText: currentIndex >= 0 ? currentText : "Select a zone"
        onActivated: i => node.edit({ output_id: Roon.zones[i].id, name: Roon.zones[i].name })
    }
    // dropdown: values [{title, value}].
    Controls.ComboBox {
        id: dropBox
        visible: node.kind === "dropdown"
        Layout.fillWidth: true
        model: node.kind === "dropdown" ? (node.spec.values || []) : []
        textRole: "title"
        currentIndex: (node.spec.values || []).findIndex(v => v.value === node.current)
        onActivated: i => node.edit(node.spec.values[i].value)
    }
    // integer: clamped to `min` (and `max` when given).
    Controls.SpinBox {
        id: intBox
        visible: node.kind === "integer"
        Layout.fillWidth: true
        editable: true
        from: node.spec.min !== undefined ? Number(node.spec.min) : -2147483647
        to: node.spec.max !== undefined ? Number(node.spec.max) : 2147483647
        value: node.current !== undefined && node.current !== null ? Number(node.current) : from
        onValueModified: node.edit(value)
    }
    // string
    Controls.TextField {
        id: strBox
        visible: node.kind === "string"
        Layout.fillWidth: true
        maximumLength: node.spec.maxlength !== undefined ? Number(node.spec.maxlength) : 32767
        text: node.current !== undefined && node.current !== null ? String(node.current) : ""
        onTextEdited: node.edit(text)
    }
    Controls.Label {
        visible: node.error !== ""
        Layout.fillWidth: true
        text: node.error
        color: Kirigami.Theme.negativeTextColor
        wrapMode: Text.Wrap
    }
}
