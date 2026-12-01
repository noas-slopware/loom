import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's MUSE, laid out the Kirigami way: a page with the filter list on the left and the chosen
// filter's editor on the right when there is room, and on a phone the list alone with each filter
// opening as its own page (the back arrow returns). Roon.zoneDsp: { supported, loading,
// endpoints [{oid, name}], endpoint, config { activePreset, activePresetIsModified, autoApply,
// isApplyPending, canBypass, canRestore, isBypass, presets, eqPresets, addTypes }, items [...] }.
Kirigami.Page {
    id: page
    title: "MUSE"
    padding: 0

    readonly property var dsp: Roon.zoneDsp || ({})
    readonly property var cfg: dsp.config || null
    // Roon's order: the fixed filters before, the ones you arranged, the fixed ones after.
    readonly property var items: (dsp.items || []).slice().sort((a, b) => ({ before: 0, items: 1, after: 2 })[a.group] - ({ before: 0, items: 1, after: 2 })[b.group])
    readonly property bool split: width >= Kirigami.Units.gridUnit * 44
    property string selectedOid: ""
    readonly property var selectedItem: items.find(i => i.oid === selectedOid) || null

    // Screenshot hook: pick a filter by its kind ("page@showKind@parametricEq").
    function showKind(kind) {
        const it = items.find(i => i.kind === kind);
        if (!it) return;
        selectedOid = it.oid;
        if (!split) openEditor(it.oid);
    }
    function openEditor(oid) {
        selectedOid = oid;
        if (!split && Router.window)
            Router.window.pushNav(editorComp, "museedit", { oid: oid }, { itemOid: oid });
    }
    onItemsChanged: if (split && !selectedItem && items.length > 0) selectedOid = items[0].oid
    onSplitChanged: if (split && !selectedItem && items.length > 0) selectedOid = items[0].oid
    Component.onCompleted: {
        Roon.loadZoneDsp();
        if (split && items.length > 0) selectedOid = items[0].oid;
    }
    function load() { Roon.loadZoneDsp(); }

    actions: [
        Kirigami.Action {
            text: "Apply changes"
            icon.name: "dialog-ok-apply"
            visible: !!page.cfg && !!page.cfg.isApplyPending
            displayHint: Kirigami.DisplayHint.KeepVisible
            onTriggered: Roon.muse("dspApply")
        },
        Kirigami.Action {
            text: "More"
            icon.name: "overflow-menu"
            visible: !!page.cfg
            displayHint: Kirigami.DisplayHint.AlwaysHide
            Kirigami.Action {
                text: "Automatically apply settings"
                checkable: true
                checked: !!(page.cfg && page.cfg.autoApply)
                onTriggered: Roon.muse("dspSetAutoApply", { on: checked })
            }
            Kirigami.Action {
                text: "Reset to default"
                icon.name: "edit-reset"
                onTriggered: dlg.confirm("Are you sure?", "This will reset MUSE for this zone back to the default settings. It cannot be undone.", "Reset", () => Roon.muse("dspReset"))
            }
        }
    ]

    MuseDialogs { id: dlg }
    Component {
        id: editorComp
        MuseEditorPage { }
    }

    // What the list column says when there is nothing to edit.
    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !page.cfg
        icon.name: "view-media-equalizer"
        text: !Roon.currentZoneId ? "No zone selected" : page.dsp.loading ? "Loading MUSE settings…" : "MUSE isn't available for this zone"
        explanation: !Roon.currentZoneId ? "Select a zone to make changes to MUSE." : page.dsp.loading ? "" : "Pick a zone whose output Roon can process."
    }

    RowLayout {
        anchors.fill: parent
        visible: !!page.cfg
        spacing: 0

        Controls.ScrollView {
            id: leftScroll
            Layout.fillHeight: true
            Layout.fillWidth: !page.split
            Layout.preferredWidth: page.split ? Kirigami.Units.gridUnit * 24 : -1
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

            ColumnLayout {
                id: left
                width: leftScroll.availableWidth
                spacing: Kirigami.Units.largeSpacing

                Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

                // intro
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Precision audio control"; wrapMode: Text.Wrap }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: "MUSE algorithmically alters the audio signal, using tools like EQ, upsampling, and more."
                        color: Kirigami.Theme.disabledTextColor
                    }
                }

                // endpoint picker, only when the zone has several
                FormCard.FormCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    visible: (page.dsp.endpoints || []).length > 1
                    FormCard.FormComboBoxDelegate {
                        text: "Endpoint"
                        description: "Grouped zone"
                        model: page.dsp.endpoints || []
                        textRole: "name"
                        valueRole: "oid"
                        currentIndex: Math.max(0, (page.dsp.endpoints || []).findIndex(e => e.oid === page.dsp.endpoint))
                        onActivated: i => Roon.muse("dspSelectEndpoint", { oid: page.dsp.endpoints[i].oid })
                    }
                }

                // presets
                FormCard.FormHeader { Layout.fillWidth: true; Layout.leftMargin: Kirigami.Units.largeSpacing; title: "Presets" }
                FormCard.FormCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    FormCard.FormTextDelegate {
                        text: page.cfg && page.cfg.activePreset ? page.cfg.activePreset.name : "No preset set"
                        description: page.cfg && page.cfg.activePresetIsModified ? "Modified" : ""
                    }
                    FormCard.AbstractFormDelegate {
                        Layout.fillWidth: true
                        hoverEnabled: false
                        contentItem: Flow {
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Button {
                                visible: !!page.cfg && !!page.cfg.activePresetIsModified
                                text: "Save"
                                icon.name: "document-save"
                                onClicked: Roon.muse("dspSaveActive")
                            }
                            Controls.Button {
                                visible: !!page.cfg && !!page.cfg.activePresetIsModified
                                text: "Revert"
                                icon.name: "document-revert"
                                onClicked: Roon.muse("dspRevert")
                            }
                            Controls.Button {
                                text: "Save preset as…"
                                icon.name: "document-save-as"
                                onClicked: dlg.askName("Save preset", "Preset name", "", "Save", name => Roon.muse("dspSavePreset", { name: name }))
                            }
                            Controls.Button {
                                text: "Load preset…"
                                icon.name: "document-open"
                                enabled: !!page.cfg && (page.cfg.presets || []).length > 0
                                onClicked: loadDialog.open()
                            }
                            Controls.Button {
                                text: "Manage presets"
                                icon.name: "document-edit"
                                onClicked: manageDialog.open()
                            }
                        }
                    }
                }

                // filters
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Filters" }
                    Controls.Label { text: "Bypass all filters"; color: Kirigami.Theme.disabledTextColor }
                    Controls.Switch {
                        id: bypass
                        checked: !!(page.cfg && page.cfg.isBypass)
                        enabled: !!page.cfg && (page.cfg.isBypass ? page.cfg.canRestore : page.cfg.canBypass)
                        onToggled: Roon.muse(checked ? "dspBypass" : "dspRestore")
                    }
                }
                FormCard.FormCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    Repeater {
                        model: page.items
                        delegate: ColumnLayout {
                            id: fr
                            required property var modelData
                            required property int index
                            readonly property bool selected: page.split && page.selectedOid === modelData.oid
                            Layout.fillWidth: true
                            spacing: 0
                            FormCard.FormDelegateSeparator { visible: fr.index > 0 }
                            FormCard.AbstractFormDelegate {
                                Layout.fillWidth: true
                                highlighted: fr.selected
                                onClicked: page.openEditor(fr.modelData.oid)
                                contentItem: RowLayout {
                                    spacing: Kirigami.Units.smallSpacing
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Controls.Label { Layout.fillWidth: true; text: fr.modelData.title || fr.modelData.kind; elide: Text.ElideRight }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            visible: fr.modelData.group !== "items"
                                            text: fr.modelData.group === "before" ? "Always first" : "Always last"
                                            font: Ui.smallFont
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                    }
                                    Controls.Switch {
                                        enabled: !!fr.modelData.canToggle
                                        checked: !!fr.modelData.enabled
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: checked ? "Turn this filter off" : "Turn this filter on"
                                        onToggled: Roon.muse("setDspItemEnabled", { oid: fr.modelData.oid, on: checked })
                                    }
                                    Controls.ToolButton {
                                        id: rowMenuBtn
                                        icon.name: "overflow-menu"
                                        text: "Filter actions"
                                        display: Controls.AbstractButton.IconOnly
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: text
                                        onClicked: rowMenu.popup(rowMenuBtn, 0, rowMenuBtn.height)
                                        Controls.Menu {
                                            id: rowMenu
                                            Controls.MenuItem {
                                                text: "Move up"; icon.name: "go-up"; enabled: !!fr.modelData.canMoveUp
                                                onTriggered: Roon.muse("dspMoveItem", { oid: fr.modelData.oid, dir: "up" })
                                            }
                                            Controls.MenuItem {
                                                text: "Move down"; icon.name: "go-down"; enabled: !!fr.modelData.canMoveDown
                                                onTriggered: Roon.muse("dspMoveItem", { oid: fr.modelData.oid, dir: "down" })
                                            }
                                            Controls.MenuItem {
                                                text: "Remove filter"; icon.name: "edit-delete"; enabled: !!fr.modelData.canRemove
                                                onTriggered: Roon.muse("dspRemoveItem", { oid: fr.modelData.oid })
                                            }
                                        }
                                    }
                                    Kirigami.Icon {
                                        visible: !page.split
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                                        source: "arrow-right"
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                }
                            }
                        }
                    }
                    FormCard.FormDelegateSeparator { visible: page.items.length > 0 }
                    FormCard.FormButtonDelegate {
                        text: "Add filter"
                        icon.name: "list-add"
                        enabled: !!page.cfg && (page.cfg.addTypes || []).length > 0
                        onClicked: addDialog.open()
                    }
                }

                // signal path
                FormCard.FormHeader { Layout.fillWidth: true; Layout.leftMargin: Kirigami.Units.largeSpacing; title: "Signal path" }
                FormCard.FormCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    FormCard.AbstractFormDelegate {
                        Layout.fillWidth: true
                        hoverEnabled: false
                        contentItem: SignalPathContent { showTitle: true }
                    }
                }
                Item { Layout.preferredHeight: Kirigami.Units.largeSpacing }
            }
        }

        Kirigami.Separator { Layout.fillHeight: true; visible: page.split }

        Controls.ScrollView {
            id: rightScroll
            visible: page.split
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            MuseEditor {
                x: Kirigami.Units.largeSpacing
                y: Kirigami.Units.largeSpacing
                width: rightScroll.availableWidth - Kirigami.Units.largeSpacing * 2
                itemOid: page.selectedOid
                dlg: dlg
            }
        }
    }

    // ---- dialogs
    Kirigami.Dialog {
        id: addDialog
        title: "Add filter"
        preferredWidth: Kirigami.Units.gridUnit * 20
        padding: 0
        standardButtons: Kirigami.Dialog.Cancel
        ColumnLayout {
            spacing: 0
            Repeater {
                model: page.cfg ? page.cfg.addTypes || [] : []
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label || modelData.value
                    icon.name: "view-media-equalizer"
                    onClicked: { addDialog.close(); Roon.muse("dspAddItem", { type: modelData.value }); }
                }
            }
        }
    }
    Kirigami.Dialog {
        id: loadDialog
        title: "Load preset"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: 0
        standardButtons: Kirigami.Dialog.Cancel
        ColumnLayout {
            spacing: 0
            Repeater {
                model: page.cfg ? page.cfg.presets || [] : []
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name
                    icon.name: "document-open"
                    onClicked: {
                        loadDialog.close();
                        dlg.confirm("Load preset?", "This will replace the configuration for MUSE with the selected preset. It cannot be undone.", "Load", () => Roon.muse("loadDspPreset", { oid: modelData.oid }));
                    }
                }
            }
        }
    }
    Kirigami.Dialog {
        id: manageDialog
        title: "Manage presets"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: 0
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: !page.cfg || (page.cfg.presets || []).length === 0
                text: "You don't have any presets"
                color: Kirigami.Theme.disabledTextColor
            }
            Repeater {
                model: page.cfg ? page.cfg.presets || [] : []
                delegate: Controls.ItemDelegate {
                    id: pr
                    required property var modelData
                    Layout.fillWidth: true
                    hoverEnabled: false
                    down: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label { Layout.fillWidth: true; text: pr.modelData.name; elide: Text.ElideRight }
                        Controls.ToolButton {
                            icon.name: "document-edit"
                            text: "Rename"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: text
                            onClicked: {
                                manageDialog.close();
                                dlg.askName("Rename preset", "New preset name", pr.modelData.name, "Rename",
                                            name => Roon.muse("dspRenamePreset", { oid: pr.modelData.oid, name: name }));
                            }
                        }
                        Controls.ToolButton {
                            icon.name: "edit-delete"
                            text: "Delete"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: text
                            onClicked: {
                                manageDialog.close();
                                dlg.confirm("Delete preset?", "Are you sure you want to delete this preset? This can't be undone", "Delete",
                                            () => Roon.muse("dspDeletePreset", { oid: pr.modelData.oid }));
                            }
                        }
                    }
                }
            }
        }
    }
}
