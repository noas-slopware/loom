import QtQuick
import Loom
import qs.DCommon.Common

// Roon's queue picker (dialog_queue_picker): the queue's ⋮ asks which items before it adds them to a playlist, adds them to a
// tag or exports them. Rows are "N previously queued items" and "N upcoming items"; Continue hands the choice on as one of
// the scopes loomd knows (previous, upcoming, all).
LoomDialog {
    id: root
    // "playlist", "tag" or "export".
    property string what: "playlist"
    property bool wantPrevious: false
    property bool wantUpcoming: true
    signal chosen(string what, string scope)
    dialogWidth: 440
    heading: what === "tag" ? "Add to tag" : what === "export" ? "Export" : "Add to a playlist"

    // Where the playing track sits in the queue, and what is on either side of it.
    readonly property int nowIndex: {
        for (let i = 0; i < Roon.queue.count; i++)
            if (Roon.queue.get(i).current)
                return i;
        return Roon.queue.count;
    }
    readonly property int previous: nowIndex
    readonly property int upcoming: Math.max(0, Roon.queue.count - nowIndex - 1)
    function begin(w) {
        what = w;
        wantPrevious = false;
        wantUpcoming = upcoming > 0;
        if (!wantUpcoming && previous > 0)
            wantPrevious = true;
        open();
    }
    readonly property string scope: wantPrevious && wantUpcoming ? "all" : wantPrevious ? "previous" : wantUpcoming ? "upcoming" : ""

    LineText {
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Style.onSurfaceVariant
        text: root.what === "tag" ? "Select which queue items you want to add, then press continue to select a tag."
            : root.what === "export" ? "Select which queue items you want to add, then press continue to choose export options."
            : "Select which queue items you want to add, then press continue to select a playlist."
    }
    DCheck {
        width: parent.width
        enabled: root.previous > 0
        checked: root.wantPrevious
        text: root.previous === 1 ? "1 previously queued item" : root.previous + " previously queued items"
        onToggled: on => root.wantPrevious = on
    }
    DCheck {
        width: parent.width
        enabled: root.upcoming > 0
        checked: root.wantUpcoming
        text: root.upcoming === 1 ? "1 upcoming item" : root.upcoming + " upcoming items"
        onToggled: on => root.wantUpcoming = on
    }
    LineText {
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        font.pixelSize: Style.fontSizeSmall
        color: Style.onSurfaceVariant
        text: "To select individual queue items, right-click or long press them in the queue."
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton {
            variant: "filled"
            text: "Continue"
            enabled: root.scope !== ""
            onClicked: { const s = root.scope, w = root.what; root.close(); root.chosen(w, s); }
        }
    ]
}
