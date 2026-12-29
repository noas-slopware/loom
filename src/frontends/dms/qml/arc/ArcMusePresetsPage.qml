import QtQuick
import qs.DCommon.Widgets
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common

// ARC's Presets: drag to reorder, and a menu to rename, change the icon or delete. Changes sync with the account.
ArcPage {
    id: page
    title: "Presets"
    readonly property var presets: ArcApi.muse.presets || []
    actions: LoomButton { variant: "tonal"; iconName: "add"; text: "New preset"; onClicked: nameDialog.get().begin(null) }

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
                LoomIconButton {
                    id: more
                    iconName: "more_horiz"
                    tooltipText: "More"
                    onClicked: menu.open()
                    ActionMenu {
                        id: menu
                        x: more.width - width
                        y: more.height
                        items: [{ text: "Rename", icon: "edit", action: "rename" }, { text: "Change icon", icon: "image", action: "icon" }, { text: "Delete", icon: "delete", action: "delete" }]
                        onTriggered: a => {
                            if (a === "rename") nameDialog.get().begin(row.modelData);
                            else if (a === "icon") { icons.get().preset = row.modelData; icons.get().open(); }
                            else { confirm.get().preset = row.modelData; confirm.get().open(); }
                        }
                    }
                },
                DIcon {
                    size: Style.iconSize
                    visible: !row.first || !row.last
                    name: "drag_indicator"
                    color: Style.onSurfaceVariant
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

    Lazy {
        id: nameDialog
        TextPrompt {
            property var preset: null
            function begin(p) { preset = p; ask(p ? p.name : ""); }
            heading: preset ? "Rename preset" : "New preset"
            label: "Name"
            confirmText: preset ? "Rename" : "Create"
            emptyError: "Enter a name."
            onAccepted: name => { if (preset) ArcApi.call("updateDspPreset", { dspPresetId: preset.dspPresetId, name: name }); else ArcApi.call("newDspPreset", { name: name }); }
        }
    }
    Lazy {
        id: icons
        LoomDialog {
            id: icons
            property var preset: ({})
            heading: "Icon"
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: Object.keys(Fmt.PRESET_SYMBOLS)
                    delegate: LoomIconButton {
                        required property string modelData
                        iconName: Fmt.presetSymbol(modelData)
                        buttonSize: 56
                        variant: icons.preset.icon === modelData ? "filled" : "tonal"
                        tooltipText: modelData
                        onClicked: { ArcApi.call("updateDspPreset", { dspPresetId: icons.preset.dspPresetId, icon: modelData }); icons.close(); }
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: icons.close() } ]
        }
    }
    Lazy {
        id: confirm
        ConfirmDialog {
            property var preset: ({})
            heading: "Delete preset?"
            message: "“" + (preset.name || "") + "” is removed from your account."
            confirmText: "Delete"
            onConfirmed: ArcApi.call("deleteDspPreset", { dspPresetId: preset.dspPresetId })
        }
    }
}
