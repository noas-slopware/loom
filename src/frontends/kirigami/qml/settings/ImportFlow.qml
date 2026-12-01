import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's import by copy, as one object the window hosts (Main.qml creates one and hands it the drops):
//   addMusic()        the "Add a folder" dialog (`dialog_add_music`), also behind "Add music"
//   drop(paths)       files dropped on the window: `win_dragdrop` ("Do you want to copy these files to your Roon
//                     library?"), after the import-location checks of ST-65; local paths or file:// URLs
//   showFolders()     `dialog_settings_folders`
// The duplicates dialog (`win_import_dups`) opens by itself when loomd reports duplicates (set autoDuplicates to false
// on a second instance, such as the one in Settings, so that only one window shows it).
// Calls: importFiles {paths, location}, storageSetImportLocation {oid}, importDuplicates {paths},
// importDuplicatesDismiss.
Item {
    id: root
    property bool autoDuplicates: true
    readonly property var st: Roon.storage || ({})
    readonly property var locations: st.importLocations || []
    readonly property string missingText: st.importLocationMissingText || ""
    property var pendingPaths: []
    property string chosenOid: ""

    // Screenshot / deep-link hook: open one of the dialogs by name.
    function openDialog(which) {
        root.pendingPaths = ["/home/user/Music/new/track.flac"];
        if (which === "addmusic") addMusicDialog.open();
        else if (which === "folders") foldersDialog.open();
        else if (which === "importdrop") dropDialog.open();
        else if (which === "importpicker") pickerDialog.open();
        else if (which === "importdups") dupsDialog.open();
        else if (which === "importerror") errorDialog.open();
    }
    function localPath(u) { return String(u).replace(/^file:\/\//, ""); }
    function addMusic() { addMusicDialog.open(); }
    function showFolders() { foldersDialog.open(); }
    function drop(paths) {
        root.pendingPaths = (paths || []).map(root.localPath);
        if (root.pendingPaths.length === 0)
            return;
        if (root.locations.length === 0)
            errorDialog.open();
        else if (root.missingText !== "")
            pickerDialog.open();
        else
            dropDialog.open();
    }
    function reasonText(l) {
        const r = l.offlineReason;
        if (l.isOnline !== false && (!r || r === "Available"))
            return "";
        return r === "DirectoryEmpty" ? "This directory appears to be empty." : r === "DriveNotReady" ? "This drive is not available."
             : r === "Disabled" ? "This folder is disabled." : "This directory is not available.";
    }
    function defaultLocation() {
        const cur = root.locations.find(l => l.current && l.isOnline !== false);
        const any = root.locations.find(l => l.isOnline !== false);
        return cur ? cur.oid : any ? any.oid : "";
    }

    // Duplicates: loomd lists them in importStatus.
    readonly property var dups: (Roon.importStatus && Roon.importStatus.duplicates) || []
    onDupsChanged: if (root.autoDuplicates && dups.length > 0 && !dupsDialog.opened) dupsDialog.open()
    function openDuplicates() { dupsDialog.open(); }

    // ---- dialog_add_music
    SheetDialog {
        id: addMusicDialog
        title: "Add a folder"
        preferredWidth: Kirigami.Units.gridUnit * 26
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: addMusicDialog.close() },
            Kirigami.Action { text: "Add a folder"; icon.name: "folder-new"; onTriggered: { addMusicDialog.close(); addLocation.openAdd(); } }
        ]
        Controls.Label {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            text: "Choose this option to have Roon import your music, without moving or modifying your files."
        }
    }

    // ---- "Import error"
    Kirigami.PromptDialog {
        id: errorDialog
        title: "Import error"
        subtitle: "No import locations are available. Please add or enable one before importing."
        standardButtons: Kirigami.Dialog.Ok
        onAccepted: foldersDialog.open()
    }

    // ---- win_dragdrop
    SheetDialog {
        id: dropDialog
        title: "Add music"
        preferredWidth: Kirigami.Units.gridUnit * 28
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        onAboutToShow: root.chosenOid = root.defaultLocation()
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dropDialog.close() },
            Kirigami.Action {
                text: "Yes, copy!"
                icon.name: "edit-copy"
                enabled: root.chosenOid !== ""
                onTriggered: { Roon.muse("importFiles", { paths: root.pendingPaths, location: root.chosenOid }); dropDialog.close(); }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 26; wrapMode: Text.Wrap; text: "Do you want to copy these files to your Roon library?" }
            Controls.Label { text: "Copy these files to:"; Layout.topMargin: Kirigami.Units.smallSpacing; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            Repeater {
                model: root.locations
                delegate: Controls.RadioDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    enabled: modelData.isOnline !== false
                    checked: root.chosenOid === String(modelData.oid)
                    text: modelData.name + (modelData.freeText ? "  ·  " + modelData.freeText : "") + (root.reasonText(modelData) !== "" ? "  ·  " + root.reasonText(modelData) : "")
                    onClicked: root.chosenOid = String(modelData.oid)
                }
            }
            Controls.Label {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 26
                Layout.topMargin: Kirigami.Units.smallSpacing
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                linkColor: Kirigami.Theme.linkColor
                color: Kirigami.Theme.disabledTextColor
                text: "If you would prefer to leave them where they are, you can <a href=\"add\">Add A Folder</a>."
                onLinkActivated: { dropDialog.close(); addLocation.openAdd(); }
            }
        }
    }

    // ---- win_importlocation_picker
    SheetDialog {
        id: pickerDialog
        title: "Import location"
        preferredWidth: Kirigami.Units.gridUnit * 28
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        onAboutToShow: root.chosenOid = root.defaultLocation()
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: pickerDialog.close() },
            Kirigami.Action { text: "Add location"; icon.name: "folder-new"; onTriggered: { pickerDialog.close(); addLocation.openAdd(); } },
            Kirigami.Action {
                text: "Select"
                icon.name: "dialog-ok"
                enabled: root.chosenOid !== ""
                onTriggered: { Roon.muse("storageSetImportLocation", { oid: root.chosenOid }); pickerDialog.close(); dropDialog.open(); }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 26; wrapMode: Text.Wrap; text: root.missingText }
            Repeater {
                model: root.locations
                delegate: Controls.RadioDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    enabled: modelData.isOnline !== false
                    checked: root.chosenOid === String(modelData.oid)
                    text: modelData.name + (modelData.freeText ? "  ·  " + modelData.freeText : "") + (root.reasonText(modelData) !== "" ? "  ·  " + root.reasonText(modelData) : "")
                    onClicked: root.chosenOid = String(modelData.oid)
                }
            }
        }
    }

    // ---- win_import_dups
    SheetDialog {
        id: dupsDialog
        readonly property var info: Roon.importStatus || ({})
        property var picked: ({})
        readonly property int count: { let n = 0; for (const k in picked) if (picked[k]) ++n; return n; }
        title: info.duplicatesTitle || "Import duplicates"
        preferredWidth: Kirigami.Units.gridUnit * 36
        padding: 0
        standardButtons: Kirigami.Dialog.NoButton
        onAboutToShow: { const p = ({}); for (const d of root.dups) p[d.path] = true; picked = p; }
        onClosed: if (root.dups.length > 0) Roon.muse("importDuplicatesDismiss")
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dupsDialog.close() },
            Kirigami.Action {
                text: dupsDialog.count === 1 ? "Import 1 duplicate" : "Import " + dupsDialog.count + " duplicates"
                icon.name: "document-import"
                enabled: dupsDialog.count > 0
                onTriggered: {
                    const l = [];
                    for (const k in dupsDialog.picked) if (dupsDialog.picked[k]) l.push(k);
                    Roon.muse("importDuplicates", { paths: l });
                    dupsDialog.close();
                }
            }
        ]
        ColumnLayout {
            spacing: 0
            Controls.Label { Layout.fillWidth: true; Layout.margins: Kirigami.Units.largeSpacing; wrapMode: Text.Wrap; text: dupsDialog.info.duplicatesText || "Duplicate files were found while importing." }
            Controls.Label { Layout.fillWidth: true; Layout.leftMargin: Kirigami.Units.largeSpacing; Layout.rightMargin: Kirigami.Units.largeSpacing; Layout.bottomMargin: Kirigami.Units.smallSpacing; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor; text: dupsDialog.info.duplicatesHint || "Select which files you would like to import." }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 3
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Controls.Label { Layout.preferredWidth: 1; Layout.fillWidth: true; text: "New file name"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.preferredWidth: 1; Layout.fillWidth: true; text: "Existing track"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: "Source"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            }
            Kirigami.Separator { Layout.fillWidth: true }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 18)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.dups
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    onClicked: { const p = Object.assign({}, dupsDialog.picked); p[modelData.path] = !p[modelData.path]; dupsDialog.picked = p; }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Controls.CheckBox {
                            checked: !!dupsDialog.picked[modelData.path]
                            onToggled: { const p = Object.assign({}, dupsDialog.picked); p[modelData.path] = checked; dupsDialog.picked = p; }
                        }
                        Controls.Label { Layout.preferredWidth: 1; Layout.fillWidth: true; text: modelData.fileName; elide: Text.ElideMiddle }
                        Controls.Label { Layout.preferredWidth: 1; Layout.fillWidth: true; text: modelData.existingTrack ? modelData.existingTrack.title + (modelData.existingTrack.artist ? " · " + modelData.existingTrack.artist : "") : ""; elide: Text.ElideRight }
                        Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: modelData.existingTrack ? (modelData.existingTrack.contentSource || "") : ""; elide: Text.ElideRight }
                    }
                }
            }
        }
    }

    SettingsFoldersDialog { id: foldersDialog }
    SettingsStorageDialog { id: addLocation }
}
