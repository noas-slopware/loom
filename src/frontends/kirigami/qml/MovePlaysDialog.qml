import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Move plays" (dialog_move_plays, HM-79): "Move 1 play" / "Move N plays" over the other profiles (round
// avatar and name); a tap moves the plays to that profile (`historyMove`), says "Moved 1 play" / "Moved N plays"
// and closes. Opened from the History editor; `args` is what historyMove takes besides the profile: {plays} or,
// for Select all, {page, all, except}.
SheetDialog {
    id: dlg
    property var args: ({})
    property int n: 0
    signal moved
    readonly property var others: (Roon.profiles || []).filter(p => p.id !== Roon.profileId)
    title: n === 1 ? "Move 1 play" : "Move " + n + " plays"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dlg.close() } ]

    function openFor(a, count) {
        args = a;
        n = count;
        open();
    }
    function shotOpen() { openFor({ plays: ["1", "2"] }, 2); }

    ColumnLayout {
        spacing: 0
        Repeater {
            model: dlg.others
            delegate: Controls.ItemDelegate {
                id: pr
                required property var modelData
                Layout.fillWidth: true
                onClicked: {
                    Roon.muse("historyMove", Object.assign({}, dlg.args, { profile: pr.modelData.oid }));
                    if (Router.window)
                        Router.window.showPassiveNotification(dlg.n === 1 ? "Moved 1 play" : "Moved " + dlg.n + " plays");
                    dlg.close();
                    dlg.moved();
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    PersonAvatar {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                        Layout.preferredHeight: Layout.preferredWidth
                        name: pr.modelData.name || ""
                        imageKey: pr.modelData.image || ""
                        requestSize: 120
                    }
                    Controls.Label { Layout.fillWidth: true; text: pr.modelData.name || ""; elide: Text.ElideRight }
                }
            }
        }
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.gridUnit
            visible: dlg.others.length === 0
            text: "There are no other profiles to move plays to."
            icon.name: "user"
        }
    }
}
