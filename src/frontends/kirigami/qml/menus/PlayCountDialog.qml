import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Set play count" of a track's menu: the number this profile's play count starts from. "Use recorded plays" goes back to what the
// history holds. It stays open with the Core's words when the Core refuses.
SheetDialog {
    id: root
    property string oid
    property string track
    property string error
    readonly property alias busy: answer.waiting
    readonly property bool valid: /^\d{1,9}$/.test(field.text)
    function openFor(id, title, plays) {
        oid = id;
        track = title;
        error = "";
        field.text = String(Number(plays) || 0);
        open();
    }
    function send(count) {
        if (busy)
            return;
        error = "";
        answer.expect();
        Roon.muse("trackPlayCount", { oid: oid, count: count });
    }
    CallAnswer {
        id: answer
        call: "trackPlayCount"
        onGot: (ok, text) => { if (ok) root.close(); else root.error = text; }
    }

    title: "Set play count"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    onOpened: { field.forceActiveFocus(); field.selectAll(); }
    onClosed: answer.forget()
    footerActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: root.valid && !root.busy; onTriggered: root.send(Number(field.text)) }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 22
            visible: text !== ""
            text: root.track
            textFormat: Text.PlainText
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Play count" }
            Controls.TextField {
                id: field
                Layout.fillWidth: true
                Accessible.name: "Play count"
                inputMethodHints: Qt.ImhDigitsOnly
                validator: RegularExpressionValidator { regularExpression: /^\d{0,9}$/ }
                onTextEdited: root.error = ""
                onAccepted: if (root.valid) root.send(Number(text))
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 22
                visible: root.error !== ""
                text: root.error
                wrapMode: Text.Wrap
                color: Kirigami.Theme.negativeTextColor
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 22
            text: "The count is kept on this Core for your profile. It does not add plays to your history, and later plays still add to it."
            wrapMode: Text.Wrap
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Button {
            icon.name: "view-history"
            text: "Use recorded plays"
            enabled: !root.busy
            onClicked: root.send(null)
        }
    }
}
