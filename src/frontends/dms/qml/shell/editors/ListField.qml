import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A list field of Roon's editors: genres and labels (strings: chips marked with their layer, Roon / file / edit, a box
// with the Core's suggestions, labels' "Prefer Roon" / "Prefer file" and "Additional labels?"), primary artist links and
// composers (performers: chips, "Add primary artist" / "Add composer" through the artist picker). Saves the set it ends with.
Rectangle {
    id: root
    property string key
    property var unit: ({})
    property var entry
    signal changed(var entry)
    signal addPerformer
    readonly property bool people: unit.kind === "performers"
    readonly property var values: entry !== undefined && entry.values ? entry.values : (unit.values || unit.base || [])
    readonly property string pref: entry !== undefined && entry.pref ? entry.pref : (unit.preference || "")
    function same(a, b) { return people ? ((a.id && a.id === b.id) || (!a.id && a.name === b.name)) : a === b; }
    function inLayer(v, l) { return (l || []).some(x => same(x, v)); }
    function source(v) { return inLayer(v, unit.meta) ? "Roon" : inLayer(v, unit.file) ? "File" : "Edit"; }
    function set(vals) { const e = { values: vals }; if (pref !== "" && unit.preference !== undefined) e.pref = pref; changed(e); }
    function add(t) {
        const v = String(t).trim();
        if (v === "" || values.indexOf(v) >= 0) return;
        set(values.concat([v]));
    }
    readonly property var picker: Roon.editPicker || ({})
    readonly property bool locOn: !!Roon.libraryStatus && !!Roon.libraryStatus.localizedNamesEnabled
    property bool localizedNames: true   // kept in the editor state
    readonly property string pickKind: key === "genres" ? "genres" : key === "labels" ? "labels" : ""
    implicitHeight: col.implicitHeight + Style.spacingM * 2
    radius: Style.cornerRadiusM
    color: Style.hostChipSurface
    Column {
        id: col
        x: Style.spacingL; y: Style.spacingM; width: parent.width - Style.spacingL * 2
        spacing: Style.spacingXS
        Item {
            width: parent.width
            height: lbl.implicitHeight
            LineText { id: lbl; text: root.unit.label || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            LoomIconButton { visible: root.entry !== undefined; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "check"; tooltipText: "Revert"; buttonSize: 28; onClicked: root.changed(undefined) }
        }
        Row {
            visible: root.unit.preference !== undefined && root.unit.hasFile && root.unit.hasMeta
            spacing: Style.spacingXS
            LoomButton { variant: root.pref === "meta" ? "tonal" : "text"; text: "Prefer Roon"; buttonHeight: Style.buttonHeightXS; onClicked: root.changed({ values: root.values, pref: "meta" }) }
            LoomButton { variant: root.pref === "file" ? "tonal" : "text"; text: "Prefer file"; buttonHeight: Style.buttonHeightXS; onClicked: root.changed({ values: root.values, pref: "file" }) }
        }
        LineText { visible: root.values.length === 0; text: "No value set"; color: Style.onSurfaceVariant }
        Flow {
            width: parent.width
            spacing: Style.spacingXS
            Repeater {
                model: root.values
                delegate: Rectangle {
                    id: chip
                    required property var modelData
                    readonly property string src: root.source(modelData)
                    height: 32
                    width: chipRow.implicitWidth + Style.spacingM + 4
                    radius: Style.cornerRadiusS
                    color: src === "Edit" ? Style.tertiaryContainer : Style.secondaryContainer
                    Row {
                        id: chipRow
                        x: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.spacingXS
                        CoverArt { visible: root.people; width: 22; height: 22; circle: true; imageKey: root.people ? chip.modelData.image || "" : ""; placeholderIcon: "person"; requestSize: 44; anchors.verticalCenter: parent.verticalCenter }
                        LineText { text: root.people ? chip.modelData.name || "" : String(chip.modelData); anchors.verticalCenter: parent.verticalCenter; color: chip.src === "Edit" ? Style.onTertiaryContainer : Style.onSecondaryContainer }
                        LineText { text: chip.src; font.pixelSize: Style.fontSizeSmall; anchors.verticalCenter: parent.verticalCenter; color: Style.onSurfaceVariant }
                        LoomIconButton { buttonSize: 24; iconSize: 16; iconName: "close"; tooltipText: "Remove"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.set(root.values.filter(v => !root.same(v, chip.modelData))) }
                    }
                }
            }
        }
        LoomButton {
            visible: root.people
            variant: "text"; iconName: "person_add"; buttonHeight: Style.buttonHeightXS
            text: root.key === "composers" ? "Add composer" : "Add primary artist"
            onClicked: root.addPerformer()
        }
        LoomTextField {
            id: entryField
            visible: !root.people
            width: parent.width
            placeholderText: root.key === "labels" ? "Additional labels?" : "Search for genre"
            onEdited: if (root.pickKind !== "") Roon.muse("editPicker", { kind: root.pickKind, filter: text.trim() })
            onAccepted: { root.add(text); text = ""; }
        }
        // Roon's "Localized genre names" (edit.broo:1253-1265), shown when the Core has it on. Roon matches the typed text against
        // LocalizationDict.LookupLocalizedTerm(<UI language>, "genre", name); Loom's UI is English, where that term is the genre's own name.
        Row {
            visible: root.key === "genres" && root.locOn
            spacing: Style.spacingM
            DToggle { id: locSwitch; checked: root.localizedNames; onToggled: on => root.localizedNames = on }
            LineText { anchors.verticalCenter: parent.verticalCenter; text: "Localized genre names" }
        }
        // The Core's suggestions for what is typed.
        Flow {
            visible: !root.people && entryField.text.trim() !== "" && root.picker.kind === root.pickKind
            width: parent.width
            spacing: Style.spacingXS
            Repeater {
                model: (root.picker.items || []).slice(0, 8)
                delegate: LoomChip { required property var modelData; text: modelData.name; onClicked: { root.add(modelData.name); entryField.text = ""; } }
            }
        }
    }
}
