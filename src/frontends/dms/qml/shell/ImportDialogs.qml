import QtQuick
import Loom

// Roon's importer surfaces: dropping files on the window (win_dragdrop: "Do you want to copy these files to your Roon library?",
// "Copy these files to:", "Yes, copy!" -> importFiles {paths, location}), the duplicates dialog (win_import_dups), the import
// location picker (win_importlocation_picker, "Add location"), "Add a folder" (dialog_add_music) and the Folders dialog
// (dialog_settings_folders) that "Import error" leads to. Fill the window with it: the drop area covers it, the dialogs float.
Item {
    id: root
    property var storageDialog          // the Settings StorageDialog, for "Add A Folder" / "Add location"
    readonly property var st: Roon.importStatus || ({})
    readonly property var locs: Roon.importLocations.items || []
    property var paths: []
    property string location: ""
    function openAddMusic() { addMusic.open(); }
    function openLocationPicker() { picker.open(); }
    function openFolders() { folders.open(); }
    function localPath(u) { let p = u.toString(); if (p.startsWith("file://")) p = decodeURIComponent(p.substring(7)); return p; }
    signal addFolderRequested
    function addFolder() { if (storageDialog) storageDialog.addFolder(); else addFolderRequested(); }

    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: d => {
            const p = (d.urls || []).filter(u => String(u).startsWith("file:")).map(u => root.localPath(u));
            // Images only belong to the open editor, not to an import.
            if (!p.length || p.every(x => /\.(jpe?g|png|gif|webp)$/i.test(x))) return;
            root.paths = p;
            root.location = (root.locs.find(l => l.current) || root.locs[0] || {}).oid || "";
            if (!root.locs.length) noLocations.open(); else confirm.open();
        }
    }
    Connections {
        target: Roon
        function onImportStatusChanged() { if ((root.st.duplicates || []).length && !dups.visible) dups.begin(); }
    }

    // win_dragdrop
    DDialog {
        id: confirm
        heading: "Import"
        StyledText { width: parent.width; text: "Do you want to copy these files to your Roon library?"; font.pixelSize: Ui.fontSizeLarge; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; text: root.paths.length === 1 ? root.paths[0] : root.paths.length + " items"; color: Theme.onSurfaceVariant; elide: Text.ElideMiddle }
        StyledText { text: "Copy these files to:"; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
        Repeater {
            model: root.locs
            delegate: ListRow {
                required property var modelData
                required property int index
                width: confirm.availableWidth
                height: 52
                first: index === 0
                last: index === root.locs.length - 1
                selected: root.location === modelData.oid
                interactive: modelData.online !== false
                opacity: modelData.online === false ? 0.5 : 1
                onClicked: root.location = modelData.oid
                StyledText { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                StyledText { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: modelData.online === false ? modelData.offlineReason : modelData.freeText || ""; color: Theme.onSurfaceVariant }
            }
        }
        StyledText { width: parent.width; textFormat: Text.StyledText; linkColor: Theme.primary; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
            text: 'If you would prefer to leave them where they are, you can <a href="add">Add A Folder</a>.'
            onLinkActivated: { confirm.close(); root.addFolder(); } }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: confirm.close() },
            DButton { variant: "filled"; text: "Yes, copy!"; enabled: root.location !== ""; onClicked: { confirm.close(); Roon.muse("importFiles", { paths: root.paths, location: root.location }); } }
        ]
    }
    DDialog {
        id: noLocations
        heading: "Import error"
        StyledText { width: parent.width; text: "No import locations are available. Please add or enable one before importing."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "filled"; text: "OK"; onClicked: { noLocations.close(); folders.open(); } } ]
    }
    // win_import_dups
    DDialog {
        id: dups
        property var picked: []
        readonly property var rows: root.st.duplicates || []
        function begin() { picked = rows.map(r => r.path); open(); }
        heading: root.st.duplicatesTitle || "Import duplicates"
        dialogWidth: 700
        bodySpacing: 2
        StyledText { width: parent.width; text: root.st.duplicatesText || "Duplicate files were found while importing."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; text: root.st.duplicatesHint || "Select which files you would like to import."; color: Theme.onSurfaceVariant; bottomPadding: Ui.spacingS }
        Row {
            width: parent.width
            leftPadding: 40
            Repeater { model: root.st.duplicatesColumns || ["New file name", "Existing track", "Source"]; delegate: StyledText { required property string modelData; width: (dups.availableWidth - 40) / 3; text: modelData; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant } }
        }
        Repeater {
            model: dups.rows
            delegate: ListRow {
                id: dr
                required property var modelData
                width: dups.availableWidth
                height: 48
                onClicked: dups.picked = dups.picked.indexOf(dr.modelData.path) >= 0 ? dups.picked.filter(p => p !== dr.modelData.path) : dups.picked.concat([dr.modelData.path])
                DCheck { id: dck; width: 36; anchors.verticalCenter: parent.verticalCenter; checked: dups.picked.indexOf(dr.modelData.path) >= 0; onToggled: dr.clicked() }
                Row {
                    anchors.left: dck.right; anchors.verticalCenter: parent.verticalCenter
                    readonly property real w: (dups.availableWidth - 40) / 3
                    StyledText { width: parent.w; text: dr.modelData.fileName || "" }
                    StyledText { width: parent.w; text: dr.modelData.existingTrack ? dr.modelData.existingTrack.title || "" : "" }
                    StyledText { width: parent.w; text: dr.modelData.existingTrack ? dr.modelData.existingTrack.contentSource || "" : ""; color: Theme.onSurfaceVariant }
                }
            }
        }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: { dups.close(); Roon.muse("importDuplicatesDismiss"); } },
            DButton { variant: "filled"; enabled: dups.picked.length > 0; text: dups.picked.length === 1 ? "Import 1 duplicate" : "Import " + dups.picked.length + " duplicates"; onClicked: { dups.close(); Roon.muse("importDuplicates", { paths: dups.picked }); } }
        ]
    }
    // win_importlocation_picker
    DDialog {
        id: picker
        heading: "Import location"
        bodySpacing: 2
        StyledText { visible: !!Roon.storage.importLocationMissingText; width: parent.width; text: Roon.storage.importLocationMissingText || ""; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone; bottomPadding: Ui.spacingS }
        Repeater {
            model: root.locs
            delegate: ListRow {
                required property var modelData
                required property int index
                width: picker.availableWidth
                height: 52
                first: index === 0
                last: index === root.locs.length - 1
                selected: !!modelData.current
                interactive: modelData.online !== false
                onClicked: { Roon.muse("storageSetImportLocation", { oid: modelData.oid }); picker.close(); }
                StyledText { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                StyledText { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: modelData.online === false ? modelData.offlineReason : modelData.freeText || ""; color: Theme.onSurfaceVariant }
            }
        }
        buttons: [
            DButton { variant: "text"; iconName: "create_new_folder"; text: "Add location"; onClicked: { picker.close(); root.addFolder(); } },
            DButton { variant: "text"; text: "Cancel"; onClicked: picker.close() }
        ]
    }
    // dialog_add_music
    DDialog {
        id: addMusic
        heading: "Add a folder"
        StyledText { width: parent.width; text: "Choose this option to have Roon import your music, without moving or modifying your files."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: addMusic.close() }, DButton { variant: "filled"; iconName: "create_new_folder"; text: "Add a folder"; onClicked: { addMusic.close(); root.addFolder(); } } ]
    }
    // dialog_settings_folders
    DDialog {
        id: folders
        heading: "Folders"
        bodySpacing: 2
        readonly property var list: Roon.storage.locations || []
        StyledText { width: parent.width; bottomPadding: Ui.spacingS; text: "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way, unless you explicitly choose to add or delete them from your library."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Repeater {
            model: folders.list
            delegate: ListRow {
                required property var modelData
                required property int index
                width: folders.availableWidth
                height: 56
                interactive: false
                first: index === 0
                last: index === folders.list.length - 1
                Column { anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: modelData.name || modelData.path || "" }
                    StyledText { width: parent.width; text: modelData.path || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall } }
            }
        }
        buttons: [ DButton { variant: "text"; iconName: "create_new_folder"; text: "Add folder"; onClicked: { folders.close(); root.addFolder(); } }, DButton { variant: "filled"; text: "Done"; onClicked: folders.close() } ]
    }
    function hook(h) {
        if (h === "drop") { paths = ["/home/noa/Music/New Album"]; location = (locs[0] || {}).oid || ""; confirm.open(); }
        else if (h === "picker") picker.open(); else if (h === "addmusic") addMusic.open(); else if (h === "folders") folders.open();
        else if (h === "noloc") noLocations.open();
    }
}
