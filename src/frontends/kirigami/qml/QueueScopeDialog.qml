import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's queue picker, the step after "Add to a playlist...", "Add to tag..." and "Export..." in the queue's ⋮:
// which part of the queue the action is about ("N previously queued items", "N upcoming items"), with Roon's hint
// that single items are picked by selecting them in the queue. Continue hands the scope on: previous, upcoming or all.
SheetDialog {
    id: root
    property int previous: 0
    property int upcoming: 0
    property string purpose: "playlist"
    signal chosen(string purpose, string scope)

    readonly property string scope: prevBox.checked && upBox.checked ? "all" : prevBox.checked ? "previous" : upBox.checked ? "upcoming" : ""
    function items(n, what) { return n === 1 ? "1 " + what + " item" : n + " " + what + " items"; }
    function openFor(p) {
        purpose = p;
        const c = Ui.queueCounts();
        previous = c.previous;
        upcoming = c.upcoming;
        prevBox.checked = false;
        upBox.checked = root.upcoming > 0;
        if (root.upcoming === 0 && root.previous > 0)
            prevBox.checked = true;
        open();
    }

    title: purpose === "tag" ? "Add to tag" : purpose === "export" ? "Export" : "Add to a playlist"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Continue"
            icon.name: "go-next"
            enabled: root.scope !== ""
            onTriggered: { const s = root.scope, p = root.purpose; root.close(); root.chosen(p, s); }
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.CheckBox {
            id: prevBox
            visible: root.previous > 0
            text: root.items(root.previous, "previously queued")
        }
        Controls.CheckBox {
            id: upBox
            visible: root.upcoming > 0
            text: root.items(root.upcoming, "upcoming")
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            Layout.preferredWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "To select individual queue items, right-click or long press them in the queue."
        }
    }
}
