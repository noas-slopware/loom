import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Device setup (dialog_audio_device_setup, device_setup.broo): the product header with "Identify this device",
// the bridged product, then every field loomd sends in setup.device.fields (Roon's order, only the supported ones),
// the advanced ones behind "Show advanced". Each change is `zoneSetupSet {field, value}` inside loomd's setup
// transaction; Save commits it, Cancel or closing aborts it. "Load defaults" is zoneSetupRestoreDefaults.
SheetDialog {
    id: root
    readonly property var zs: Roon.zoneSetup || ({})
    readonly property var setup: zs.setup || ({})
    readonly property var dev: setup.device || ({})
    readonly property bool mine: !!setup.active && setup.kind === "device"
    readonly property bool ready: mine && !!setup.loaded
    readonly property var fields: dev.fields || []
    // A new zoneSetup object arrives whenever any setup field changes. Replacing this list
    // rebuilds every dropdown, so an open list closes as soon as it is shown. Keep the
    // previous list when the published fields are unchanged.
    property var shownFields: []
    property bool showAdvanced: false
    property bool committed: false
    property bool wasReady: false
    function syncShownFields() {
        const next = root.ready ? (root.fields || []) : []
        if (JSON.stringify(next) !== JSON.stringify(root.shownFields))
            root.shownFields = next
    }
    onFieldsChanged: syncShownFields()

    // From Zone settings / the zone menu: an endpoint of the selected zone.
    function openFor(endpointOid) {
        resetState();
        Roon.muse("zoneSetupBegin", { endpoint: endpointOid, kind: "device" });
        open();
    }
    // From Settings > Audio: an audio device row (loomd enables a RAAT server device first).
    function openForDevice(deviceOid) {
        resetState();
        Roon.muse("zoneSetupBeginDevice", { oid: deviceOid });
        open();
    }
    function resetState() { showAdvanced = false; committed = false; wasReady = false; }
    function setField(key, value) { Roon.muse("zoneSetupSet", { field: key, value: value }); }

    title: "Device setup"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [
        Kirigami.Action {
            text: "Cancel"
            icon.name: "dialog-cancel"
            onTriggered: root.close()
        },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: root.ready && !!root.setup.hasUnsavedChanges
            onTriggered: { root.committed = true; Roon.muse("zoneSetupSave"); root.close(); }
        }
    ]
    onReadyChanged: {
        syncShownFields();
        if (ready)
            wasReady = true;
        else if (wasReady && opened && !committed)
            close();   // the device went away (Roon pops the dialog)
    }
    onClosed: if (!committed && root.mine) Roon.muse("zoneSetupCancel")

    // The product picker (dialog_device_picker) for this device or its bridged device.
    DevicePickerDialog {
        id: picker
        parent: root.parent
        onPicked: product => {
            if (picker.bridged)
                Roon.muse("zoneSetupIdentifyBridged", { product: product });
            else
                Roon.muse("zoneSetupIdentify", { product: product });
        }
    }
    function shotPicker() { picker.openFor({ device: dev.deviceOid, deviceName: dev.deviceName, current: dev.product }); }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // `running: visible` is not enough: a closed Kirigami.Dialog keeps its content, and a child whose own
        // visible stays true keeps the BusyIndicator animation alive. That animation asks for a frame every
        // vsync, which on software GL is the idle high CPU after Device setup has been opened once.
        Controls.BusyIndicator {
            visible: root.opened && !root.ready
            running: visible
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
            Layout.preferredHeight: Kirigami.Units.gridUnit * 3
        }

        RowLayout {
            visible: root.ready
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Controls.Button {
                flat: true
                icon.name: "edit-reset"
                text: "Load defaults"
                onClicked: Roon.muse("zoneSetupRestoreDefaults")
            }
        }

        // The device's product, then the bridged one (Roon: "Audio device" / "Bridge device").
        ProductCard {
            visible: root.ready
            heading: root.dev.supportsBridgedProduct ? "Bridge device" : "Audio device"
            product: root.dev.product || ({})
            deviceName: root.dev.deviceName || ""
            canIdentify: !!root.dev.supportsProduct
            onIdentify: picker.openFor({ device: root.dev.deviceOid, deviceName: root.dev.deviceName, current: root.dev.product })
        }
        ProductCard {
            visible: root.ready && !!root.dev.supportsBridgedProduct
            heading: "Audio device"
            product: root.dev.bridgedProduct || ({})
            deviceName: root.dev.bridgedDeviceName || ""
            canIdentify: true
            onIdentify: picker.openFor({ device: root.dev.deviceOid, deviceName: root.dev.bridgedDeviceName, current: root.dev.bridgedProduct, bridged: true })
        }

        Repeater {
            model: root.shownFields.filter(f => !f.advanced)
            delegate: FieldRow { required property var modelData; field: modelData }
        }

        Controls.Button {
            visible: root.ready && root.fields.some(f => !!f.advanced)
            flat: true
            icon.name: root.showAdvanced ? "arrow-up" : "arrow-down"
            text: root.showAdvanced ? "Hide advanced" : "Show advanced"
            onClicked: root.showAdvanced = !root.showAdvanced
        }
        Repeater {
            model: root.showAdvanced ? root.shownFields.filter(f => !!f.advanced) : []
            delegate: FieldRow { required property var modelData; field: modelData }
        }
    }

    component ProductCard: RowLayout {
        id: card
        property string heading
        property var product: ({})
        property string deviceName
        property bool canIdentify
        signal identify
        readonly property bool known: !!product.oid
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing
        Item {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 4
            Layout.preferredHeight: Kirigami.Units.gridUnit * 4
            Image {
                id: art
                anchors.fill: parent
                visible: status === Image.Ready
                fillMode: Image.PreserveAspectFit
                source: card.product.lineArt ? Roon.artUrl(card.product.lineArt, 160) : ""
                asynchronous: true
            }
            Kirigami.Icon {
                anchors.fill: parent
                visible: !art.visible
                source: "audio-card"
                color: Kirigami.Theme.disabledTextColor
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Controls.Label { text: card.heading; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            Controls.Label {
                Layout.fillWidth: true
                text: card.known ? (card.product.name || card.product.model || "") : "Unidentified device"
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: card.deviceName
                color: Kirigami.Theme.disabledTextColor
                wrapMode: Text.Wrap
            }
            Controls.Button {
                visible: card.canIdentify
                Layout.topMargin: Kirigami.Units.smallSpacing
                flat: true
                icon.name: "search"
                text: card.known ? "Not your device?" : "Identify this device"
                onClicked: card.identify()
            }
        }
    }

    // One field of Roon's list: switch, choice (dropdown), number (text field, empty = null) or the external source
    // controls list with its "Add external source control" menu.
    component FieldRow: ColumnLayout {
        id: row
        property var field: ({})
        readonly property string kind: field.kind || ""
        readonly property var options: field.options || []
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Separator { Layout.fillWidth: true; opacity: 0.5 }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label {
                    Layout.fillWidth: true
                    text: row.field.label || ""
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: row.field.help || ""
                    wrapMode: Text.Wrap
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            Controls.Switch {
                visible: row.kind === "switch"
                checked: !!row.field.value
                enabled: !row.field.locked
                onToggled: root.setField(row.field.key, checked)
                Accessible.name: row.field.label || ""
            }
        }
        Controls.ComboBox {
            visible: row.kind === "choice"
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 18
            // Keep the label list when a field refresh repeats the same options. Assigning a
            // new array resets the ComboBox and closes a list that has just opened.
            property var choiceLabels: row.options.map(o => o.label)
            model: choiceLabels
            currentIndex: row.options.findIndex(o => o.value === row.field.value
                                                     || (o.value !== null && row.field.value !== null && String(o.value) === String(row.field.value)))
            onActivated: index => root.setField(row.field.key, row.options[index].value)
            Accessible.name: row.field.label || ""
        }
        Controls.TextField {
            visible: row.kind === "number"
            Layout.maximumWidth: Kirigami.Units.gridUnit * 10
            placeholderText: row.field.placeholder || ""
            text: row.field.value === null || row.field.value === undefined ? "" : String(row.field.value)
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            onEditingFinished: {
                const t = text.trim();
                const v = t === "" ? null : Number(t);
                if (v === null || !isNaN(v))
                    root.setField(row.field.key, v);
            }
            Accessible.name: row.field.label || ""
        }
        // "sources": the set controls with a remove button, then the add link and its menu.
        Repeater {
            model: row.kind === "sources" ? (row.field.value || []) : []
            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Kirigami.Icon { source: "input-keyboard-virtual"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Kirigami.Units.iconSizes.small }
                Controls.Label {
                    Layout.fillWidth: true
                    text: (parent.modelData.extension ? parent.modelData.extension + ": " : "") + (parent.modelData.name || "")
                    elide: Text.ElideRight
                }
                Controls.ToolButton {
                    icon.name: "edit-delete-remove"
                    text: "Remove"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: root.setField(row.field.key, (row.field.value || []).map(x => x.oid).filter(o => o !== parent.modelData.oid))
                }
            }
        }
        Controls.Button {
            id: addSource
            visible: row.kind === "sources" && row.options.length > 0
            flat: true
            icon.name: "list-add"
            text: row.field.addLabel || "Add external source control"
            onClicked: addMenu.popup(addSource, 0, addSource.height)
            SheetMenu {
                id: addMenu
                Instantiator {
                    model: row.kind === "sources" ? row.options : []
                    delegate: Controls.MenuItem {
                        required property var modelData
                        text: modelData.label
                        onTriggered: root.setField(row.field.key, (row.field.value || []).map(x => x.oid).concat([modelData.value]))
                    }
                    onObjectAdded: (i, o) => addMenu.insertItem(i, o)
                    onObjectRemoved: (i, o) => addMenu.removeItem(o)
                }
            }
        }
    }
}
