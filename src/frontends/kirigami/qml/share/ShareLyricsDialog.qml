import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's dialog_share_track_lyrics: "Choose up to 8 lyrics". The lines come from shareCard.lyricsLines (shareCardLyrics);
// tapping a line selects it (numbered in the order chosen), tapping it again drops it. "Continue" hands the chosen
// lines back, "Cancel" keeps what the card had.
SheetDialog {
    id: dlg
    readonly property var lines: Roon.shareCard.lyricsLines || []
    readonly property bool loaded: Roon.shareCard.lyricsLines !== undefined
    property var picked: []   // line indexes in the order they were chosen
    signal linesPicked(var lines)

    function openFor(current) {
        picked = [];
        const have = current || [];
        for (const t of have) {
            const i = lines.indexOf(t);
            if (i >= 0)
                picked.push(i);
        }
        picked = picked.slice();
        Roon.muse("shareCardLyrics");
        open();
    }
    function toggle(i) {
        const at = picked.indexOf(i);
        const next = picked.slice();
        if (at >= 0)
            next.splice(at, 1);
        else if (next.length < 8)
            next.push(i);
        else
            return;
        picked = next;
    }

    title: "Choose up to 8 lyrics"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Continue"
            icon.name: "go-next"
            onTriggered: { dlg.linesPicked(dlg.picked.map(i => dlg.lines[i])); dlg.close(); }
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dlg.close() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.BusyIndicator { visible: !dlg.loaded; running: visible; Layout.alignment: Qt.AlignHCenter; Layout.margins: Kirigami.Units.largeSpacing }
        Controls.Label {
            visible: dlg.loaded && dlg.lines.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing * 2
            horizontalAlignment: Text.AlignHCenter
            color: Kirigami.Theme.disabledTextColor
            text: "No lyrics selected"
        }
        ListView {
            id: list
            visible: dlg.lines.length > 0
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 18, contentHeight)
            clip: true
            model: dlg.lines
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property int index
                required property string modelData
                readonly property int number: dlg.picked.indexOf(index) + 1
                width: ListView.view.width
                highlighted: number > 0
                onClicked: dlg.toggle(index)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Rectangle {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 1.5
                        Layout.preferredHeight: Layout.preferredWidth
                        radius: width / 2
                        color: row.number > 0 ? Kirigami.Theme.highlightColor : "transparent"
                        border.width: 1
                        border.color: row.number > 0 ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        Controls.Label {
                            anchors.centerIn: parent
                            text: row.number > 0 ? String(row.number) : ""
                            color: Kirigami.Theme.highlightedTextColor
                        }
                    }
                    Controls.Label { Layout.fillWidth: true; text: row.modelData; wrapMode: Text.Wrap }
                }
            }
        }
    }
}
