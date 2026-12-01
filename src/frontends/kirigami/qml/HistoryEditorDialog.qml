import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's History editor for the plays ticked on the History page: move them to another profile or
// delete them (with Roon's confirmation). plays = the rows' playOid values.
Kirigami.Dialog {
    id: root
    property var plays: []
    signal done
    readonly property int n: plays.length
    readonly property var others: (Roon.profiles || []).filter(p => p.id !== Roon.profileId)
    readonly property string noun: n === 1 ? "1 play" : n + " plays"

    title: "History editor"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label { Layout.fillWidth: true; text: root.n === 1 ? "Editing 1 play" : "Editing " + root.n + " plays"; font.weight: Font.DemiBold }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { Layout.fillWidth: true; text: "Move plays to another profile."; wrapMode: Text.Wrap }
            RowLayout {
                Layout.fillWidth: true
                Controls.ComboBox {
                    id: target
                    Layout.fillWidth: true
                    model: root.others
                    textRole: "name"
                    enabled: root.others.length > 0
                }
                Controls.Button {
                    text: "Move plays"
                    icon.name: "go-next"
                    enabled: root.others.length > 0 && target.currentIndex >= 0 && root.n > 0
                    onClicked: {
                        Roon.muse("historyMove", { plays: root.plays, profile: root.others[target.currentIndex].oid });
                        if (Router.window) Router.window.showPassiveNotification(root.n === 1 ? "Moved 1 play" : "Moved " + root.n + " plays");
                        root.close();
                        root.done();
                    }
                }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { Layout.fillWidth: true; text: "Remove plays from your history."; wrapMode: Text.Wrap }
            Controls.Button {
                text: "Delete plays"
                icon.name: "edit-delete"
                enabled: root.n > 0
                onClicked: confirm.open()
            }
        }
    }

    Kirigami.PromptDialog {
        id: confirm
        title: "Delete history"
        subtitle: "Are you sure you want to remove " + (root.n === 1 ? "1 item" : root.n + " items") + " from your play history?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: confirm.close() },
            Kirigami.Action {
                text: "Delete"
                icon.name: "edit-delete"
                onTriggered: {
                    Roon.muse("historyDelete", { plays: root.plays });
                    confirm.close();
                    root.close();
                    root.done();
                }
            }
        ]
    }
}
