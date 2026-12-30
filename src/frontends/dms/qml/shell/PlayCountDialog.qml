import QtQuick
import Loom
import qs.DCommon.Common

// "Set play count" of a track's menu: the number this profile's play count starts from. "Use recorded plays" goes back to
// what the history holds. It stays open with the Core's words when the Core refuses.
LoomDialog {
    id: root
    property string oid
    property string track
    property int plays: 0
    property bool busy: false
    property string errorText
    heading: "Set play count"
    dialogWidth: 420
    function begin(id, title, count) {
        oid = id; track = title; plays = count;
        busy = false; errorText = "";
        field.text = String(count);
        open();
    }
    readonly property bool valid: /^\d{1,9}$/.test(field.text.trim())
    function send(count) {
        if (busy) return;
        busy = true; errorText = "";
        answer.arm();
        Roon.muse("trackPlayCount", { oid: oid, count: count });
    }
    onOpened: field.focusAndSelect()
    onClosed: answer.disarm()
    CallResultWatcher {
        id: answer
        call: "trackPlayCount"
        onGot: (ok, text) => { root.busy = false; if (ok) root.close(); else root.errorText = text; }
    }
    LineText { visible: text !== ""; width: parent.width; text: root.track; font.weight: Style.fontWeightMedium }
    LoomTextField {
        id: field
        width: parent.width
        labelText: "Play count"
        inputMethodHints: Qt.ImhDigitsOnly
        validator: RegularExpressionValidator { regularExpression: /^[0-9]{0,9}$/ }
        isError: root.errorText !== ""
        supportingText: root.errorText
        onAccepted: if (root.valid) root.send(Number(text))
        onEdited: root.errorText = ""
    }
    LineText {
        width: parent.width
        text: "The count is kept on this Core for your profile. It does not add plays to your history, and later plays still add to it."
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap; elide: Text.ElideNone
    }
    LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "history"; text: "Use recorded plays"; enabled: !root.busy; onClicked: root.send(null) }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: "Save"; enabled: root.valid && !root.busy; onClicked: root.send(Number(field.text)) }
    ]
}
