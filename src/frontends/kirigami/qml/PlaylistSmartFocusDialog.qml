import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Edit Focus" of a Smart playlist (DT-112, playlist_detail.edit_focus). Roon puts the browser into the smart
// playlist editor; here the browser is opened on its own page: set the Focus there, then come back and Save to
// write the open browser's criteria (focus, filter, heart and sort) into this playlist (updateSmartPlaylist).
SheetDialog {
    id: root
    property string oid: ""
    property string title_: ""
    property string kind: "album"           // album | track
    readonly property string browserPage: kind === "track" ? "tracks" : "albums"

    title: "Edit Focus"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            onTriggered: {
                Roon.muse("updateSmartPlaylist", { oid: root.oid, page: root.browserPage });
                root.close();
            }
        }
    ]
    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "\"" + root.title_ + "\" keeps the " + (root.kind === "track" ? "tracks" : "albums") + " that match its Focus. Open "
                  + (root.kind === "track" ? "My Tracks" : "My Albums") + ", set the Focus you want, then press Save to store it in this playlist."
        }
        Controls.Button {
            text: root.kind === "track" ? "Open My Tracks" : "Open My Albums"
            icon.name: "view-filter"
            onClicked: {
                const p = Router.window.showPage(root.browserPage);
                if (p && p.openFocus)
                    p.openFocus();
            }
        }
    }
}
