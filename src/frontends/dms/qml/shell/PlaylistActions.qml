import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's playlist actions, shared by My Playlists, the rail and a playlist page:
// "Create playlist" (popup_create_playlist: name, Cancel / Create), "Edit playlist"
// (rename, with Delete) and the delete confirmation in Roon's words.
// The calls themselves are Roon.createPlaylist / renamePlaylist / deletePlaylist.
Item {
    id: root
    anchors.fill: parent
    signal openAlbumsFocus

    function newPlaylist() {
        createDialog.get().name = "";
        createDialog.get().open();
    }
    function newSmartPlaylist() {
        smartMode = "pick";
        smartPickerDialog.get().trackName = "";
        smartPickerDialog.get().trackFilter = "";
        smartTrackFavs = false;
        smartPickerDialog.get().open();
    }
    function newFolder(parentId) {
        folderParentId = parentId || "";
        folderEditId = "";
        folderDialog.get().name = "";
        folderDialog.get().open();
    }
    function renameFolder(folderId, oldName) {
        folderParentId = "";
        folderEditId = folderId || "";
        folderDialog.get().name = oldName || "";
        folderDialog.get().open();
    }
    // Roon's dialog_playlist_folder_browser: "Move playlist" (Move here) or "Copy playlist" (Copy here, with a name).
    property string moveMode: "move"
    property string moveTarget: ""
    function move(oid, mode) {
        root.subject = Roon.playlistRow(oid);
        root.moveMode = mode === "copy" && !root.subject.smart ? "copy" : "move";
        root.moveTarget = root.subject.folderId || "";
        moveDialog.get().name = (root.subject.title || "") + " (copy)";
        moveDialog.get().open();
    }
    // The folder dialog's header: the folder's path from "Playlists" (a wrap of names with arrows), then the new / old name.
    function folderPath() {
        const all = Roon.playlistFolders || [];
        const names = [];
        let f = all.find(x => x.id === (folderEditId !== "" ? (all.find(y => y.id === folderEditId) || {}).parentId : folderParentId)) || null;
        for (let guard = 0; f && guard < 12; guard++) {
            names.unshift(f.name || "");
            f = f.parentId ? all.find(x => x.id === f.parentId) : null;
        }
        return ["Playlists"].concat(names);
    }
    function edit(oid) {
        root.subject = Roon.playlistRow(oid);
        editDialog.get().name = root.subject.title || "";
        editOwner = root.subject.owner || "";
        editFolder = root.subject.folderId || "";
        editDialog.get().open();
    }
    function confirmDelete(oid) {
        root.subject = Roon.playlistRow(oid);
        deleteDialog.get().open();
    }
    property string folderParentId: ""
    property string folderEditId: ""
    property string editOwner: ""
    property string editFolder: ""
    property string smartMode: "pick"
    property bool smartTrackFavs: false
    function customFolders() {
        const list = Roon.playlistFolders || [], out = [];
        for (let i = 0; i < list.length; i++)
            if (list[i].custom) out.push(list[i]);
        return out;
    }
    property var subject: ({})

    // --- shared pieces -------------------------------------------------------------------
    component NameField: LoomTextField {
        width: parent ? parent.width : 0
    }

    // --- Create playlist -----------------------------------------------------------------
    Lazy {
        id: createDialog
        LoomDialog {
            id: createDialog
            property alias name: createName.text
            dialogWidth: 480
            onOpened: createName.forceActiveFocus()
            function create() {
                if (createName.text.trim() === "")
                    return;
                Roon.createPlaylist(createName.text.trim());
                close();
            }
            heading: "Create playlist"
            bodySpacing: Style.spacingL
            Column {
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                NameField { id: createName; onAccepted: createDialog.create() }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: createDialog.close() },
                LoomButton { variant: "text"; text: "Create"; enabled: createName.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: createDialog.create() }
            ]
        }
    }

    // --- Edit playlist (name, owner/shared, folder, Delete) --------------------------------
    Lazy {
        id: editDialog
        LoomDialog {
            id: editDialog
            property alias name: editName.text
            dialogWidth: 480
            onOpened: { editName.forceActiveFocus(); editName.selectAll(); }
            readonly property bool nameChanged: editName.text.trim() !== "" && editName.text.trim() !== (root.subject.title || "")
            readonly property bool ownerChanged: Roon.features.playlistTools && root.editOwner !== (root.subject.owner || "")
            readonly property bool folderChanged: root.editFolder !== (root.subject.folderId || "")
            readonly property bool changed: nameChanged || ownerChanged || folderChanged
            function save() {
                if (nameChanged)
                    Roon.renamePlaylist(root.subject.oid, editName.text.trim());
                if (ownerChanged)
                    Roon.setPlaylistOwner(root.subject.oid, root.editOwner);
                if (folderChanged)
                    Roon.movePlaylist(root.subject.oid, root.editFolder);
                close();
            }
            heading: "Edit playlist"
            bodySpacing: Style.spacingL
            Column {
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                NameField { id: editName; onAccepted: editDialog.save() }
            }
            Column {
                visible: Roon.features.playlistTools
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Owner"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    LoomChip {
                        text: "Shared (all profiles)"
                        selected: root.editOwner === ""
                        onClicked: root.editOwner = ""
                    }
                    Repeater {
                        model: Roon.profiles || []
                        delegate: LoomChip {
                            required property var modelData
                            text: modelData.name || ""
                            selected: root.editOwner === String(modelData.oid || modelData.id || "")
                            onClicked: root.editOwner = String(modelData.oid || modelData.id || "")
                        }
                    }
                }
            }
            Column {
                visible: root.customFolders().length > 0
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Folder"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    LoomChip {
                        text: "My Playlists"
                        selected: root.editFolder === ""
                        onClicked: root.editFolder = ""
                    }
                    Repeater {
                        model: root.customFolders()
                        delegate: LoomChip {
                            required property var modelData
                            text: modelData.name || ""
                            selected: root.editFolder === modelData.id
                            onClicked: root.editFolder = modelData.id
                        }
                    }
                }
            }
            // Roon's "Playlist image" (Add / Change / Remove image) and, for a read-only service playlist, the
            // note and "Save a local copy" (playlistExtras for the open playlist).
            Column {
                readonly property var ex: Roon.playlistExtras || ({})
                readonly property bool mine: String(ex.oid || "") === String(root.subject.oid || "")
                visible: mine
                width: parent.width
                spacing: Style.spacingXS
                LineText { visible: !!parent.ex.supportsCover; text: "Playlist image"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                Row {
                    visible: !!parent.ex.supportsCover && !parent.ex.readOnly
                    spacing: Style.spacingS
                    LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: parent.parent.ex.hasCustomCover ? "Change image" : "Add image"; onClicked: if (!Ui.sandboxed) playlistCoverFile.open() }
                    LoomButton { visible: !!parent.parent.ex.hasCustomCover; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Remove image"; onClicked: Roon.muse("playlistCover", { oid: root.subject.oid, remove: true }) }
                }
                LineText { visible: !!parent.ex.coverError; width: parent.width; text: parent.ex.coverError || ""; color: Style.error; wrapMode: Text.WordWrap }
                LineText { visible: !!parent.ex.readOnlyNote; width: parent.width; text: parent.ex.readOnlyNote || ""; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap }
                LoomButton { visible: !!parent.ex.readOnly; variant: "tonal"; text: "Save a local copy"; onClicked: { Roon.muse("clonePlaylistToLocal", { oid: root.subject.oid }); editDialog.close(); } }
                FileDialog {
                    id: playlistCoverFile
                    nameFilters: ["Images (*.png *.jpg *.jpeg)"]
                    onAccepted: Roon.muse("playlistCover", { oid: root.subject.oid, path: selectedFile.toString().replace(/^file:\/\//, "") })
                }
            }
            buttons: [
                LoomButton {
                        visible: !!root.subject.deletable
                        variant: "text"
                        text: "Delete playlist"
                        onClicked: { editDialog.close(); deleteDialog.get().open(); }
                    },
                LoomButton { variant: "text"; text: "Cancel"; onClicked: editDialog.close() },
                LoomButton { variant: "text"; text: "Save"; enabled: editDialog.changed; opacity: enabled ? 1 : 0.38; onClicked: editDialog.save() }
            ]
        }
    }

    // --- New / Rename folder -------------------------------------------------------------
    Lazy {
        id: folderDialog
        LoomDialog {
            id: folderDialog
            property alias name: folderName.text
            dialogWidth: 480
            property string problem: ""
            onOpened: { problem = ""; folderWatch.disarm(); folderName.forceActiveFocus(); folderName.selectAll(); }
            function save() {
                const n = folderName.text.trim();
                if (n === "") return;
                problem = "";
                // Roon keeps the dialog open and shows the Core's error ("Enter a valid name", "Folder hierarchy is too deep.", ...).
                if (!Roon.mock) {
                    folderWatch.call = root.folderEditId !== "" ? "renamePlaylistFolder" : "createPlaylistFolder";
                    folderWatch.arm();
                }
                if (root.folderEditId !== "") Roon.renamePlaylistFolder(root.folderEditId, n);
                else Roon.createPlaylistFolder(n, root.folderParentId);
                if (Roon.mock) close();
            }
            CallResultWatcher {
                id: folderWatch
                onGot: (ok, text) => { if (ok) folderDialog.close(); else folderDialog.problem = text; }
            }
            heading: root.folderEditId !== "" ? "Rename folder" : "New folder"
            bodySpacing: Style.spacingL
            // The folder's path (path_arrow): Playlists > ... > the folder, or "New Folder" for a new one.
            Flow {
                width: parent.width
                spacing: Style.spacingXS
                Repeater {
                    model: root.folderPath().concat([root.folderEditId !== "" ? (folderName.text || "") : "New Folder"])
                    delegate: Row {
                        required property string modelData
                        required property int index
                        spacing: Style.spacingXS
                        DIcon { visible: index > 0; name: "chevron_right"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                        LineText { text: modelData; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
            }
            Column {
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                NameField { id: folderName; onAccepted: folderDialog.save() }
            }
            LineText { visible: folderDialog.problem !== ""; width: parent.width; text: folderDialog.problem; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: folderDialog.close() },
                LoomButton { variant: "text"; text: root.folderEditId !== "" ? "Save" : "Create"; enabled: folderName.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: folderDialog.save() }
            ]
        }
    }

    // --- Move or copy a playlist (dialog_playlist_folder_browser) -------------------------
    Lazy {
        id: moveDialog
        LoomDialog {
            id: moveDialog
            property alias name: copyName.text
            dialogWidth: 480
            heading: root.moveMode === "copy" ? "Copy playlist" : "Move playlist"
            bodySpacing: Style.spacingL
            LineText {
                width: parent.width
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: "Choose a folder for \"" + (root.subject.title || "") + "\"."
            }
            // The copy's name (a smart playlist can only be moved).
            Column {
                visible: root.moveMode === "copy"
                width: parent.width
                spacing: Style.spacingXS
                LineText { text: "Name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                NameField { id: copyName }
            }
            LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "create_new_folder"; text: "New folder"; onClicked: { moveDialog.close(); root.newFolder(root.moveTarget); } }
            FolderTree {
                width: parent.width
                selected: root.moveTarget
                onPicked: id => root.moveTarget = id
            }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: moveDialog.close() },
                LoomButton {
                        variant: "filled"
                        text: root.moveMode === "copy" ? "Copy here" : "Move here"
                        enabled: root.moveMode === "copy" ? copyName.text.trim() !== "" : root.moveTarget !== (root.subject.folderId || "")
                        onClicked: {
                            if (root.moveMode === "copy") Roon.muse("copyPlaylistToFolder", { oid: root.subject.oid, name: copyName.text.trim(), folder: root.moveTarget });
                            else Roon.movePlaylist(root.subject.oid, root.moveTarget);
                            moveDialog.close();
                        }
                    }
            ]
        }
    }

    // --- New Smart Playlist picker (Roon: Tracks or Albums) ------------------------------
    Lazy {
        id: smartPickerDialog
        LoomDialog {
            id: smartPickerDialog
            property alias trackFilter: smartTrackFilter.text
            property alias trackName: smartTrackName.text
            dialogWidth: 480
            heading: "New Smart Playlist"
            bodySpacing: Style.spacingL
            LineText {
                width: parent.width
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: root.smartMode === "pick"
                    ? "Smart Playlists can be made from tracks or albums. Pick one to get started."
                    : "Tracks matching these criteria will automatically stay in this playlist."
            }
            Column {
                visible: root.smartMode === "pick"
                width: parent.width
                spacing: 2
                ListRow {
                    width: parent.width; height: Math.max(72, spAlbIcText.implicitHeight + Style.spacingM * 2); first: true; 
                    onClicked: { smartPickerDialog.close(); root.openAlbumsFocus(); }
                    DIcon { id: spAlbIc; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: "album"; color: Style.primary }
                    Column {
                        id: spAlbIcText
                        anchors.left: spAlbIc.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: "Albums"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                        // wraps in a narrow dialog instead of running past the row's edge
                        LineText { width: parent.width; text: "Open My Albums Focus to build criteria and save a Smart Playlist."; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                }
                ListRow {
                    width: parent.width; height: Math.max(72, spTrkIcText.implicitHeight + Style.spacingM * 2); last: true; 
                    onClicked: { root.smartMode = "tracks"; smartTrackName.forceActiveFocus(); }
                    DIcon { id: spTrkIc; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: "music_note"; color: Style.primary }
                    Column {
                        id: spTrkIcText
                        anchors.left: spTrkIc.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: "Tracks"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                        // wraps in a narrow dialog instead of running past the row's edge
                        LineText { width: parent.width; text: "Create a dynamic track playlist from favourites or a text filter."; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                }
            }
            Column {
                visible: root.smartMode === "tracks"
                width: parent.width
                spacing: Style.spacingM
                Column {
                    width: parent.width; spacing: Style.spacingXS
                    LineText { text: "Name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    NameField { id: smartTrackName }
                }
                Column {
                    width: parent.width; spacing: Style.spacingXS
                    LineText { text: "Text filter (optional)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    NameField { id: smartTrackFilter }
                }
                ListRow {
                    width: parent.width; height: 56; first: true; last: true; 
                    onClicked: root.smartTrackFavs = !root.smartTrackFavs
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: "Favourites only" }
                    DToggle { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: root.smartTrackFavs; onToggled: on => root.smartTrackFavs = on }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: root.smartMode === "tracks" ? "Back" : "Cancel"; onClicked: root.smartMode === "tracks" ? (root.smartMode = "pick") : smartPickerDialog.close() },
                LoomButton {
                        visible: root.smartMode === "tracks"
                        text: "Create"
                        enabled: smartTrackName.text.trim() !== ""
                        onClicked: {
                            Roon.createTrackSmartPlaylist(smartTrackName.text.trim(), smartTrackFilter.text.trim(), root.smartTrackFavs);
                            smartPickerDialog.close();
                        }
                    }
            ]
        }
    }

    // --- Delete confirmation (Roon's text) -----------------------------------------------
    Lazy {
        id: deleteDialog
        LoomDialog {
            id: deleteDialog
            dialogWidth: 480
            heading: "Delete playlist"
            bodySpacing: Style.spacingL
            LineText {
                width: parent.width
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                color: Style.onSurfaceVariant
                // Roon's text (its stray capital in "Permanently" left out).
                text: "Are you sure you want to delete the playlist \"" + (root.subject.title || "") + "\"? Playlists from your hard drive will be permanently deleted. Playlists from streaming services will be removed from that service."
            }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: deleteDialog.close() },
                LoomButton { variant: "text"; text: "Delete"; onClicked: { Roon.deletePlaylist(root.subject.oid); deleteDialog.close(); } }
            ]
        }
    }
}
