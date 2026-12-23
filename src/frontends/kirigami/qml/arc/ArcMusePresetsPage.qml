import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ArcFmt.js" as Fmt

// ARC's Presets: drag to reorder, and a menu to rename, change the icon or delete. Changes sync with the account.
Kirigami.ScrollablePage {
    id: page
    title: "Presets"
    property var navArgs: ({})
    function reload() {}
    readonly property var presets: ArcApi.muse.presets || []
    property var order: presets.map(p => p.dspPresetId)
    readonly property var byId: { const m = {}; for (const p of presets) m[p.dspPresetId] = p; return m; }

    actions: Kirigami.Action {
        icon.name: "list-add"
        text: "New preset"
        onTriggered: nameDialog.ask("New preset", "Create", "list-add", "", name => ArcApi.call("newDspPreset", { name: name }))
    }

    ListView {
        id: list
        model: page.order
        moveDisplaced: Transition { YAnimator { duration: Kirigami.Units.longDuration; easing.type: Easing.InOutQuad } }
        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            iconName: "view-media-equalizer"
            text: "No presets"
            hint: "A preset keeps every MUSE setting, one per pair of headphones for example."
        }
        delegate: Item {
            id: slot
            required property string modelData
            required property int index
            readonly property var preset: page.byId[modelData] || ({})
            width: ListView.view.width
            height: row.implicitHeight
            Controls.ItemDelegate {
                id: row
                width: slot.width
                text: slot.preset.name || ""
                highlighted: slot.modelData === ArcApi.muse.presetId
                onClicked: ArcApi.call("selectDspPreset", { dspPresetId: slot.modelData })
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.ListItemDragHandle {
                        listItem: row
                        listView: list
                        onMoveRequested: (oldIndex, newIndex) => {
                            const o = page.order.slice();
                            o.splice(newIndex, 0, o.splice(oldIndex, 1)[0]);
                            page.order = o;
                        }
                        onDropped: {
                            ArcApi.call("reorderDspPresets", { ids: page.order });
                            page.order = Qt.binding(() => page.presets.map(p => p.dspPresetId));
                        }
                    }
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        source: Fmt.presetIcon(slot.preset.icon)
                        color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: row.text
                        elide: Text.ElideRight
                        color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                    Controls.ToolButton {
                        id: more
                        icon.name: "overflow-menu"
                        text: "More"
                        display: Controls.AbstractButton.IconOnly
                        onClicked: { menu.preset = slot.preset; menu.popup(more, 0, more.height); }
                    }
                }
            }
        }
    }

    SheetMenu {
        id: menu
        property var preset: ({})
        Controls.MenuItem {
            text: "Rename"
            icon.name: "edit-rename"
            onTriggered: { const id = menu.preset.dspPresetId; nameDialog.ask("Rename preset", "Rename", "edit-rename", menu.preset.name, name => ArcApi.call("updateDspPreset", { dspPresetId: id, name: name })); }
        }
        Controls.MenuItem { text: "Change icon"; icon.name: "preferences-desktop-icons"; onTriggered: { icons.preset = menu.preset; icons.open(); } }
        Controls.MenuItem { text: "Delete"; icon.name: "edit-delete"; onTriggered: { confirm.preset = menu.preset; confirm.open(); } }
    }
    SheetDialog {
        id: icons
        property var preset: ({})
        title: "Icon"
        preferredWidth: Kirigami.Units.gridUnit * 18
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel
        Flow {
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: Object.keys(Fmt.PRESET_ICONS)
                delegate: Controls.ToolButton {
                    required property string modelData
                    icon.name: Fmt.presetIcon(modelData)
                    icon.width: Kirigami.Units.iconSizes.medium
                    icon.height: Kirigami.Units.iconSizes.medium
                    display: Controls.AbstractButton.IconOnly
                    text: modelData
                    checkable: true
                    checked: icons.preset.icon === modelData
                    onClicked: { ArcApi.call("updateDspPreset", { dspPresetId: icons.preset.dspPresetId, icon: modelData }); icons.close(); }
                }
            }
        }
    }
    Kirigami.PromptDialog {
        id: confirm
        property var preset: ({})
        title: "Delete preset?"
        subtitle: "“" + (preset.name || "") + "” is removed from your account."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Delete"; icon.name: "edit-delete"; onTriggered: { confirm.close(); ArcApi.call("deleteDspPreset", { dspPresetId: confirm.preset.dspPresetId }); } }
        ]
    }
    ArcNameDialog { id: nameDialog }
}
