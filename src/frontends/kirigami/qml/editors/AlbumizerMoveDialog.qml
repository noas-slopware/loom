import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Move to disc" dialog of the track grouping editor (dialog_albumizer_move_tracks, ED-155): "1 track will be moved:" /
// "N tracks will be moved:", "Move to disc N" (the other discs), "Move tracks to new disc" (a number), "Move 1 track" /
// "Move N tracks", "Cancel". Sends albumizerMoveTracks {tracks: [oid...], to: mediaNumber}.
SheetDialog {
    id: root
    property var tracks: []        // track oids
    property var discNumbers: []   // the discs the tracks can go to (not the one they are on)
    property int fromDisc: 1
    property string choice: "disc"
    property int disc: 1

    readonly property int newNumber: Number(newField.text) > 0 ? Number(newField.text) : 0
    readonly property string moveText: tracks.length === 1 ? "Move 1 track" : "Move " + tracks.length + " tracks"

    function openFor(oids, all, from) {
        tracks = oids || [];
        fromDisc = from || 1;
        discNumbers = (all || []).filter(n => n !== fromDisc);
        choice = discNumbers.length > 0 ? "disc" : "new";
        disc = discNumbers.length > 0 ? discNumbers[0] : 1;
        newField.text = String((all && all.length > 0 ? Math.max.apply(null, all) : 0) + 1);
        open();
    }
    function submit() {
        const to = choice === "disc" ? disc : newNumber;
        if (to > 0) {
            Roon.muse("albumizerMoveTracks", { tracks: Array.from(tracks), to: to });
            close();
        }
    }

    title: "Move to disc"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing * 2
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.moveText
            icon.name: "go-jump"
            enabled: root.tracks.length > 0 && (root.choice === "disc" || root.newNumber > 0)
            onTriggered: root.submit()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.tracks.length === 1 ? "1 track will be moved:" : root.tracks.length + " tracks will be moved:"
        }
        Controls.ButtonGroup { id: group }
        Repeater {
            model: root.discNumbers
            delegate: Controls.RadioButton {
                required property int modelData
                Layout.fillWidth: true
                Controls.ButtonGroup.group: group
                text: "Move to disc " + modelData
                checked: root.choice === "disc" && root.disc === modelData
                onToggled: { root.choice = "disc"; root.disc = modelData; }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.RadioButton {
                Controls.ButtonGroup.group: group
                text: "Move tracks to new disc"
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
