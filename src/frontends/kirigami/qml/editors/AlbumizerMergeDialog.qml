import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Merge discs" dialog of the track grouping editor (dialog_albumizer_merge_discs, ED-154): "1 track will be merged
// into:" / "N tracks will be merged into:", the disc list ("Disc N"), "Merge discs", "Cancel".
// Sends albumizerMergeDiscs {discs: [mediaNumber...], to: mediaNumber}.
SheetDialog {
    id: root
    property var sources: []       // the ticked discs
    property var discNumbers: []   // every disc of the album
    property int trackCount: 0     // the tracks on the ticked discs
    property int target: 1

    function openFor(src, all, count) {
        sources = src || [];
        discNumbers = all || [];
        trackCount = count || 0;
        // The first disc that is not merged away, else the first ticked one.
        const rest = discNumbers.filter(n => sources.indexOf(n) < 0);
        target = rest.length > 0 ? rest[0] : (sources.length > 0 ? sources[0] : 1);
        open();
    }

    function submit() { Roon.muse("albumizerMergeDiscs", { discs: Array.from(sources), to: target }); close(); }

    title: "Merge discs"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing * 2
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Merge discs"
            icon.name: "merge"
            onTriggered: root.submit()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.trackCount === 1 ? "1 track will be merged into:" : root.trackCount + " tracks will be merged into:"
        }
        Controls.ButtonGroup { id: group }
        Repeater {
            model: root.discNumbers
            delegate: Controls.RadioButton {
                required property int modelData
                Layout.fillWidth: true
                Controls.ButtonGroup.group: group
                text: "Disc " + modelData
                checked: root.target === modelData
                onToggled: root.target = modelData
            }
        }
    }
}
