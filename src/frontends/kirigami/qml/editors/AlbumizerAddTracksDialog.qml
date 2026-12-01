import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Add tracks" dialog of the track grouping editor (dialog_albumizer_add_tracks, ED-152): "Add 1 track" / "Add N tracks",
// "Keep original disc numbers", "Add tracks to disc N" (one per disc), "Add tracks to new disc" (a number), "Cancel".
// Sends albumizerAddTracks {tracks: [oid...], mediaNumber?}; without mediaNumber the tracks keep their own disc numbers.
SheetDialog {
    id: root
    property var tracks: []        // track oids
    property var discNumbers: []   // the album's discs
    property string choice: "keep" // "keep", "disc" or "new"
    property int disc: 1
    signal added()

    readonly property int newNumber: Number(newField.text) > 0 ? Number(newField.text) : 0
    readonly property string addText: tracks.length === 1 ? "Add 1 track" : "Add " + tracks.length + " tracks"

    function openFor(oids, discs) {
        tracks = oids || [];
        discNumbers = discs || [];
        choice = "keep";
        disc = discNumbers.length > 0 ? discNumbers[0] : 1;
        newField.text = String((discNumbers.length > 0 ? Math.max.apply(null, discNumbers) : 0) + 1);
        open();
    }
    function submit() {
        const args = { tracks: Array.from(tracks) };
        if (choice === "disc") args.mediaNumber = disc;
        else if (choice === "new" && newNumber > 0) args.mediaNumber = newNumber;
        Roon.muse("albumizerAddTracks", args);
        close();
        added();
    }

    title: "Add tracks"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing * 2
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.addText
            icon.name: "list-add"
            enabled: root.tracks.length > 0 && (root.choice !== "new" || root.newNumber > 0)
            onTriggered: root.submit()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.ButtonGroup { id: group }
        Controls.RadioButton {
            Layout.fillWidth: true
            Controls.ButtonGroup.group: group
            text: "Keep original disc numbers"
            checked: root.choice === "keep"
            onToggled: root.choice = "keep"
        }
        Repeater {
            model: root.discNumbers
            delegate: Controls.RadioButton {
                required property int modelData
                Layout.fillWidth: true
                Controls.ButtonGroup.group: group
                text: "Add tracks to disc " + modelData
                checked: root.choice === "disc" && root.disc === modelData
                onToggled: { root.choice = "disc"; root.disc = modelData; }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.RadioButton {
                Controls.ButtonGroup.group: group
                text: "Add tracks to new disc"
                checked: root.choice === "new"
                onToggled: root.choice = "new"
            }
            Controls.TextField {
                id: newField
                Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 1; top: 999 }
                enabled: root.choice === "new"
            }
        }
    }
}
