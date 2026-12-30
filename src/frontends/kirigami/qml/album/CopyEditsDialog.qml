import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Copy edits to another version": the open album's edits onto another version of it in the library. It stays open with the Core's
// answer (what it copied, or why it could not).
SheetDialog {
    id: root
    property string from
    property var versions: []
    property string picked: ""
    property string reply: ""
    property bool failed: false
    readonly property alias busy: answer.waiting
    function openFor(oid, rows) {
        from = oid;
        versions = rows.filter(v => !v.current);
        picked = versions.length === 1 ? String(versions[0].oid) : "";
        reply = "";
        failed = false;
        open();
    }
    function pick(oid) { picked = oid; reply = ""; }
    function copy() {
        reply = "";
        answer.expect();
        Roon.muse("albumCopyEdits", { from: from, to: picked });
    }
    CallAnswer {
        id: answer
        call: "albumCopyEdits"
        onGot: (ok, text) => { root.failed = !ok; root.reply = text; }
    }

    title: "Copy edits to another version"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    onClosed: answer.forget()
    footerActions: [
        Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.busy ? "Copying..." : "Copy edits"
            icon.name: "edit-copy"
            enabled: root.picked !== "" && !root.busy
            onTriggered: root.copy()
        }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.margins: Kirigami.Units.largeSpacing
            text: "Choose the version to copy this version's edits to. Title, artist, original release and recording dates, performers, credits, genres, tags and flags are copied. Edits the other version already has are kept. The version name, its release date, label, catalogue number, images and track edits are not copied."
            wrapMode: Text.Wrap
        }
        Repeater {
            model: root.versions
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                readonly property bool on: root.picked === String(modelData.oid)
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 26
                enabled: !root.busy
                Accessible.role: Accessible.RadioButton
                Accessible.name: (modelData.version || modelData.title || "") + ", " + facts.text
                Accessible.checkable: true
                Accessible.checked: on
                onClicked: root.pick(String(modelData.oid))
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.RadioButton {
                        id: radio
                        focusPolicy: Qt.NoFocus
                        Accessible.ignored: true
                        onClicked: root.pick(String(row.modelData.oid))
                        // A binding on `checked` itself would be lost on the first click.
                        Binding { target: radio; property: "checked"; value: row.on }
                    }
                    CoverImage {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                        imageKey: row.modelData.image || ""
                        requestSize: 120
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: row.modelData.version || row.modelData.title || ""; textFormat: Text.PlainText; elide: Text.ElideRight }
                        Controls.Label {
                            id: facts
                            Layout.fillWidth: true
                            text: [row.modelData.tracks ? Ui.plural(row.modelData.tracks, "track") : "", row.modelData.formatText || row.modelData.format || ""]
                                  .concat(Ui.listOf(row.modelData.storageLocations)).filter(x => !!x).join(" · ")
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                }
            }
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.reply !== ""
            type: root.failed ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
            text: root.reply
        }
    }
}
