import QtQuick
import Loom
import "ArcFmt.js" as Fmt

// ARC's Presets: drag to reorder, and a menu to rename, change the icon or delete. Changes sync with the account.
ArcPage {
    id: page
    title: "Presets"
    readonly property var presets: ArcApi.muse.presets || []
    actions: DButton { variant: "tonal"; iconName: "add"; text: "New preset"; onClicked: nameDialog.begin(null) }

    EmptyState {
        visible: page.presets.length === 0
        width: parent.width
        icon: "tune"
        text: "No presets"
        hint: "A preset keeps every MUSE setting, one per pair of headphones for example."
    }
    Repeater {
        id: list
        model: page.presets
        delegate: SettingRow {
            id: row
            required property var modelData
            required property int index
            first: index === 0
            last: index === page.presets.length - 1
            interactive: true
            selected: modelData.dspPresetId === ArcApi.muse.presetId
            iconName: Fmt.presetSymbol(modelData.icon)
            title: modelData.name || ""
            onClicked: ArcApi.call("selectDspPreset", { dspPresetId: modelData.dspPresetId })
            trailing: [
                DIconButton {
                    id: more
                    icon: "more_horiz"
                    tooltip: "More"
                    onClicked: menu.open()
                    DMenu {
                        id: menu
                        x: more.width - width
                        y: more.height
                        items: [{ text: "Rename", icon: "edit", action: "rename" }, { text: "Change icon", icon: "image", action: "icon" }, { text: "Delete", icon: "delete", action: "delete" }]
                        onTriggered: a => {
                            if (a === "rename") nameDialog.begin(row.modelData);
                            else if (a === "icon") { icons.preset = row.modelData; icons.open(); }
                            else { confirm.preset = row.modelData; confirm.open(); }
                        }
                    }
                },
                DIcon {
                    visible: !row.first || !row.last
                    name: "drag_indicator"
                    color: Theme.onSurfaceVariant
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -8
                        cursorShape: Qt.SizeVerCursor
                        preventStealing: true
                        drag.target: row
                        drag.axis: Drag.YAxis
                        property real startY: 0
                        onPressed: { startY = row.y; row.z = 10; }
                        onReleased: {
                            const step = Math.round((row.y - startY) / (row.height + 2));
                            const to = Math.max(0, Math.min(list.count - 1, row.index + step));
                            const ids = page.presets.map(p => p.dspPresetId);
                            row.y = startY;
                            row.z = 0;
                            if (to === row.index) return;
                            ids.splice(to, 0, ids.splice(row.index, 1)[0]);
                            ArcApi.call("reorderDspPresets", { ids: ids });
                        }
                        onCanceled: { row.y = startY; row.z = 0; }
                    }
                }
            ]
        }
    }

    TextPrompt {
        id: nameDialog
        property var preset: null
        function begin(p) { preset = p; ask(p ? p.name : ""); }
        heading: preset ? "Rename preset" : "New preset"
        label: "Name"
        confirmText: preset ? "Rename" : "Create"
        emptyError: "Enter a name."
        onAccepted: name => { if (preset) ArcApi.call("updateDspPreset", { dspPresetId: preset.dspPresetId, name: name }); else ArcApi.call("newDspPreset", { name: name }); }
    }
    DDialog {
        id: icons
        property var preset: ({})
        heading: "Icon"
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater {
                model: Object.keys(Fmt.PRESET_SYMBOLS)
                delegate: DIconButton {
                    required property string modelData
                    icon: Fmt.presetSymbol(modelData)
                    buttonSize: 56
                    variant: icons.preset.icon === modelData ? "filled" : "tonal"
                    tooltip: modelData
                    onClicked: { ArcApi.call("updateDspPreset", { dspPresetId: icons.preset.dspPresetId, icon: modelData }); icons.close(); }
                }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: icons.close() } ]
    }
    ConfirmDialog {
        id: confirm
        property var preset: ({})
        heading: "Delete preset?"
        message: "“" + (preset.name || "") + "” is removed from your account."
        confirmText: "Delete"
        onConfirmed: ArcApi.call("deleteDspPreset", { dspPresetId: preset.dspPresetId })
    }
}
