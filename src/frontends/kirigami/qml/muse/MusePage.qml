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
    // Roon's expand mode: the editor takes the whole width (the list hides); Escape leaves it.
    property bool expanded: false
    property string selectedOid: ""
    readonly property bool modified: !!cfg && !!cfg.activePresetIsModified
    Shortcut { sequence: "Escape"; enabled: page.expanded; onActivated: page.expanded = false }
    // Loads a preset; Roon asks first only when the active preset has unsaved changes.
    function loadPreset(p) {
        if (modified)
            dlg.confirm("Load preset?", "This will replace the configuration for MUSE with the selected preset. It cannot be undone.", "Yes",
                        () => Roon.muse("loadDspPreset", { oid: p.oid }), "No");
        else
            Roon.muse("loadDspPreset", { oid: p.oid });
    }
    function savePresetAs() {
        dlg.askPreset({ title: "Save preset", label: "Preset name", presets: cfg ? cfg.presets : [],
                        onSave: name => Roon.muse("dspSavePreset", { name: name }) });
    }
    function editPreset(p) {
        dlg.askPreset({ title: "Rename preset", label: "Preset name", text: p.name, placeholder: "New preset name", self: p.name,
                        presets: cfg ? cfg.presets : [], onSave: name => Roon.muse("dspRenamePreset", { oid: p.oid, name: name }),
                        deleteText: "Delete",
                        onDelete: () => dlg.confirm("Delete preset?", "Are you sure you want to delete this preset? This can't be undone", "Delete",
                                                    () => Roon.muse("dspDeletePreset", { oid: p.oid })) });
    }
    // Screenshot hooks: "muse@shotPresetMenu", "muse@shotSaveAs", "muse@shotEditPreset", "muse@shotLoad".
    function shotPresetMenu() { presetMenu.popup(presetLine, 0, presetLine.height); }
    function shotSaveAs() { savePresetAs(); }
    function shotEditPreset() { if (cfg && cfg.presets && cfg.presets.length) editPreset(cfg.presets[0]); }
    function shotLoad() { if (cfg && cfg.presets && cfg.presets.length) loadPreset(cfg.presets[1] || cfg.presets[0]); }
    function shotExpand(kind) { showKind(kind || "parametricEq"); expanded = true; }
    // "muse@shotIn@parametricEq~shotEqMenu": pick the filter, then call the editor's hook.
    function shotIn(spec) {
        const p = String(spec || "").split("~");
        showKind(p[0]);
        Qt.callLater(() => { if (split) sideEditor.shot(p[1]); });
    }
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
            text: page.expanded ? "Show filters" : "Expand editor"
            icon.name: page.expanded ? "sidebar-expand-left" : "sidebar-collapse-left"
            visible: page.split && !!page.cfg && !!page.selectedItem
            tooltip: page.expanded ? "Show the filter list again (Esc)" : "Give the editor the whole width"
            onTriggered: page.expanded = !page.expanded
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
            visible: !(page.split && page.expanded)
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

            ColumnLayout {
                id: leftCol
                width: leftScroll.availableWidth
                spacing: Kirigami.Units.largeSpacing

                Item { Layout.preferredHeight: Kirigami.Units.smallSpacing }

                // intro (on a wide window the editor side shows the rest of it when a filter has no panel)
                MuseIntro {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    compact: page.split
                }

                // endpoint picker, only when the zone has several; the endpoint's name is edited in place
                FormCard.FormCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    visible: (page.dsp.endpoints || []).length > 1
                    FormCard.FormComboBoxDelegate {
                        text: "Endpoint"
                        description: "Grouped zone"
                        model: (page.dsp.endpoints || []).map(e => ({ oid: e.oid, name: e.name || "Unnamed" }))
                        textRole: "name"
                        valueRole: "oid"
                        currentIndex: Math.max(0, (page.dsp.endpoints || []).findIndex(e => e.oid === page.dsp.endpoint))
                        onActivated: i => Roon.muse("dspSelectEndpoint", { oid: page.dsp.endpoints[i].oid })
                    }
                    FormCard.FormDelegateSeparator {}
                    FormCard.FormTextFieldDelegate {
                        id: endpointName
                        readonly property var ep: (page.dsp.endpoints || []).find(e => e.oid === page.dsp.endpoint) || null
                        label: "Name"
                        placeholderText: "Unnamed"
                        text: ep ? ep.name || "" : ""
                        onEditingFinished: if (ep && text.trim() !== (ep.name || "")) Roon.muse("dspRenameEndpoint", { oid: ep.oid, name: text.trim() })
                    }
                }

                // presets: Roon's line "Presets", the active one ("*" when modified) and its menu
                FormCard.FormCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    FormCard.AbstractFormDelegate {
                        id: presetLine
                        Layout.fillWidth: true
                        onClicked: presetMenu.popup(presetLine, 0, presetLine.height)
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label { text: "Presets"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: (page.cfg && page.cfg.activePreset ? page.cfg.activePreset.name : "No preset set") + (page.modified ? "*" : "")
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                            }
                            Kirigami.Icon { source: "arrow-down"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                        }
                        MusePresetMenu {
                            id: presetMenu
                            presets: page.cfg ? page.cfg.presets || [] : []
                            footerText: "Save preset as..."
                            onLoad: p => page.loadPreset(p)
                            onEdit: p => page.editPreset(p)
                            onFooter: page.savePresetAs()
                        }
                    }
                    FormCard.AbstractFormDelegate {
                        Layout.fillWidth: true
                        visible: page.modified
                        hoverEnabled: false
                        contentItem: Flow {
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Button {
                                text: "Save"
                                icon.name: "document-save"
                                onClicked: Roon.muse("dspSaveActive")
                            }
                            Controls.Button {
                                text: "Revert"
                                icon.name: "document-revert"
                                onClicked: Roon.muse("dspRevert")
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
                            // Roon's drag handle (rows you arranged only): dropping moves the filter by as many
                            // rows as it was dragged, one dspMoveItem per row, staying inside the arranged group.
                            property real dragY: 0
                            readonly property var arranged: page.items.filter(i => i.group === "items")
                            readonly property int posInGroup: arranged.findIndex(i => i.oid === modelData.oid)
                            Layout.fillWidth: true
                            spacing: 0
                            z: handleArea.pressed ? 10 : 0
                            transform: Translate { y: fr.dragY }
                            FormCard.FormDelegateSeparator { visible: fr.index > 0 }
                            FormCard.AbstractFormDelegate {
                                Layout.fillWidth: true
                                highlighted: fr.selected || handleArea.pressed
                                onClicked: page.openEditor(fr.modelData.oid)
                                contentItem: RowLayout {
                                    spacing: Kirigami.Units.smallSpacing
                                    Kirigami.Icon {
                                        visible: fr.modelData.group === "items" && fr.arranged.length > 1
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                        Layout.preferredHeight: Layout.preferredWidth
                                        source: "handle-sort"
                                        color: Kirigami.Theme.disabledTextColor
                                        Controls.ToolTip.visible: ClientOptions.tooltips && (handleArea.containsMouse && !handleArea.pressed)
                                        Controls.ToolTip.text: "Drag to reorder"
                                        MouseArea {
                                            id: handleArea
                                            anchors.fill: parent
                                            anchors.margins: -Kirigami.Units.smallSpacing
                                            hoverEnabled: true
                                            preventStealing: true
                                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                            property real startY: 0
                                            onPressed: m => startY = mapToItem(leftCol, m.x, m.y).y
                                            onPositionChanged: m => { if (pressed) fr.dragY = mapToItem(leftCol, m.x, m.y).y - startY; }
                                            onReleased: {
                                                const steps = Math.round(fr.dragY / Math.max(1, fr.height));
                                                fr.dragY = 0;
                                                const to = Math.max(0, Math.min(fr.arranged.length - 1, fr.posInGroup + steps));
                                                const n = to - fr.posInGroup;
                                                for (let k = 0; k < Math.abs(n); ++k)
                                                    Roon.muse("dspMoveItem", { oid: fr.modelData.oid, dir: n < 0 ? "up" : "down" });
                                            }
                                            onCanceled: fr.dragY = 0
                                        }
                                    }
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
                                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                        Controls.ToolTip.text: checked ? "Turn this filter off" : "Turn this filter on"
                                        onToggled: Roon.muse("setDspItemEnabled", { oid: fr.modelData.oid, on: checked })
                                    }
                                    Controls.ToolButton {
                                        id: rowMenuBtn
                                        icon.name: "overflow-menu"
                                        text: "Filter actions"
                                        display: Controls.AbstractButton.IconOnly
                                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                        Controls.ToolTip.text: text
                                        onClicked: rowMenu.popup(rowMenuBtn, 0, rowMenuBtn.height)
                                        SheetMenu {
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

        Kirigami.Separator { Layout.fillHeight: true; visible: page.split && !page.expanded }

        Controls.ScrollView {
            id: rightScroll
            visible: page.split
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            MuseEditor {
                id: sideEditor
                x: Kirigami.Units.largeSpacing
                y: Kirigami.Units.largeSpacing
                width: rightScroll.availableWidth - Kirigami.Units.largeSpacing * 2
                itemOid: page.selectedOid
                dlg: dlg
            }
        }
    }

    // ---- dialogs
    SheetDialog {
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
}
