import QtQuick
import QtQuick.Controls as Controls
import QtCore
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's dialog_export_to_folder: "N albums will be exported", "Streaming content will not be exported", "Choose folder"
// (a folder chooser titled "Select destination folder for export"), the switch "Clean up duplicates" and "Export", which
// starts loomd's exportRun {dest, cleanUp} for the tracks of Roon.exportInfo (loomd copies, re-tags and names them).
SheetDialog {
    id: dlg
    readonly property var info: Roon.exportInfo || ({})
    property string dest: ""
    // "3 albums" for a selection (loomd titles it so), else the one item of the scope.
    readonly property string countText: {
        const sel = /^(\d+)\s+(\S.*)$/.exec(String(info.title || ""));
        if (sel)
            return sel[1] + " " + sel[2];
        const n = Number(info.count) || 0;
        const one = { album: "album", artist: "artist", composer: "composer", work: "composition", performance: "composition", playlist: "playlist", mix: "playlist" }[info.scope];
        if (one)
            return "1 " + one;
        return n === 1 ? "1 track" : n + " tracks";
    }
    signal started(string dest, bool cleanUp)

    function pickFolder() { folderChooser.open(); }
    // The folder you exported to last time comes back (Roon remembers it too).
    Settings { id: pref; category: "export"; property string lastFolder: ""; property bool cleanUp: false }
    onAboutToShow: { if (dest === "") dest = pref.lastFolder; cleanUpSwitch.checked = pref.cleanUp; }
    function setDest(path) { dest = String(path || ""); pref.lastFolder = dest; }
    function startExport() {
        if (dest === "")
            return;
        pref.cleanUp = cleanUpSwitch.checked;
        Roon.muse("exportRun", { dest: dest, cleanUp: cleanUpSwitch.checked });
        dlg.started(dest, cleanUpSwitch.checked);
        dlg.close();
    }

    title: "Export to folder"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Export"; icon.name: "document-export"; enabled: dlg.dest !== "" && !Roon.exportRun.running; onTriggered: dlg.startExport() },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dlg.close() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Layout.preferredWidth: Kirigami.Units.gridUnit * 26
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: info.itemsText ? String(info.itemsText) : dlg.countText + " will be exported"
        }
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Streaming content will not be exported"
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Button {
                text: "Choose folder"
                icon.name: "folder-open"
                onClicked: dlg.pickFolder()
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                elide: Text.ElideMiddle
                text: dlg.dest !== "" ? dlg.dest : "No folder chosen yet."
                color: dlg.dest !== "" ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            }
        }
        Controls.Switch {
            id: cleanUpSwitch
            text: "Clean up duplicates"
        }
    }

    FolderDialog {
        id: folderChooser
        title: "Select destination folder for export"
        onAccepted: dlg.setDest(decodeURIComponent(String(selectedFolder).replace(/^file:\/\//, "")))
    }
}
