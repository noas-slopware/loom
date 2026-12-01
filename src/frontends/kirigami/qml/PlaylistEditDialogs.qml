import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's playlist dialogs as Kirigami.Dialogs: Create playlist,
// Edit playlist (name, owner or shared, folder, Delete with Roon's confirmation; only what changed
// is saved), New / Rename folder, Move playlist, and New Smart Playlist (Albums opens My Albums'
// Focus; Tracks asks for a name, an optional text filter and "Favorites only").
Item {
    id: dlg

    function openCreatePlaylist() {
        createName.text = "";
        createDialog.open();
    }
    function openCreateSmartPlaylist(appliedCriteria, page) {
        // From a page with criteria applied (My Albums, My Tracks): that page's view becomes the playlist.
        smartDialog.mode = (appliedCriteria && appliedCriteria.length > 0) ? (page === "tracks" ? "trackview" : "albums") : "pick";
        smartName.text = "";
        smartFilter.text = "";
        smartFavorites.checked = false;
        smartDialog.open();
    }
    function openCreateFolder(parentId) {
        folderDialog.editId = "";
        folderDialog.parentId = parentId || "";
        folderName.text = "";
        folderDialog.open();
    }
    function openRenameFolder(folderId, curName) {
        folderDialog.editId = folderId || "";
        folderDialog.parentId = "";
        folderName.text = curName || "";
        folderDialog.open();
    }
    function openEditPlaylist(oid) {
        const row = Roon.playlistRow(oid) || ({});
        editDialog.oid = oid || "";
        editDialog.row = row;
        editName.text = row.title || "";
        editDialog.setup();
        editDialog.open();
    }
    function openMovePlaylist(oid) {
        moveDialog.oid = oid || "";
        moveDialog.row = Roon.playlistRow(oid) || ({});
        moveDialog.open();
    }

    function customFolders() {
        const list = Roon.playlistFolders || [], out = [];
        for (let i = 0; i < list.length; i++)
            if (list[i].custom)
                out.push(list[i]);
        return out;
    }
    // A text field's Enter key does the dialog's main action.
    component NameField: Controls.TextField {
        Layout.fillWidth: true
        placeholderText: "Name"
        selectByMouse: true
    }

    // --- Create playlist --------------------------------------------------------------------
    SheetDialog {
        id: createDialog
        title: "Create playlist"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        function create() {
            const n = createName.text.trim();
            if (n === "")
                return;
            Roon.createPlaylist(n);
            close();
        }
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: createDialog.close() },
            Kirigami.Action { text: "Create"; icon.name: "list-add"; enabled: createName.text.trim() !== ""; onTriggered: createDialog.create() }
        ]
        onOpened: createName.forceActiveFocus()
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            NameField { id: createName; onAccepted: createDialog.create() }
        }
    }

    // --- Edit playlist ----------------------------------------------------------------------
    SheetDialog {
        id: editDialog
        property string oid: ""
        property var row: ({})
        property var ownerOptions: []
        property var folderOptions: []
        title: "Edit playlist"
        readonly property var extras: (Roon.playlistExtras && Roon.playlistExtras.oid === oid) ? Roon.playlistExtras : ({})
        readonly property bool readOnly: !!extras.readOnly
        readonly property bool hasCover: !!extras.hasCustomCover
        readonly property bool coverOk: !!extras.supportsCover && !readOnly
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton

        readonly property string newName: editName.text.trim()
        readonly property string newOwner: ownerOptions[ownerBox.currentIndex] ? ownerOptions[ownerBox.currentIndex].id : ""
        readonly property string newFolder: folderOptions[folderBox.currentIndex] ? folderOptions[folderBox.currentIndex].id : ""
        readonly property bool nameChanged: newName !== "" && newName !== (row.title || "")
        readonly property bool ownerChanged: newOwner !== (row.owner || "")
        readonly property bool folderChanged: newFolder !== (row.folderId || "")
        readonly property bool changed: nameChanged || ownerChanged || folderChanged

        function setup() {
            Roon.muse("playlistExtras", { oid: oid });
            const owners = [{ id: "", name: "Shared (visible to all profiles)" }];
            for (const p of (Roon.profiles || []))
                owners.push({ id: String(p.oid || p.id || ""), name: p.name || "" });
            ownerOptions = owners;
            const folders = [{ id: "", name: "My Playlists" }];
            for (const f of dlg.customFolders())
                folders.push({ id: f.id, name: f.name });
            folderOptions = folders;
            ownerBox.currentIndex = Math.max(0, owners.findIndex(o => o.id === (row.owner || "")));
            folderBox.currentIndex = Math.max(0, folders.findIndex(f => f.id === (row.folderId || "")));
        }
        function save() {
            if (nameChanged)
                Roon.renamePlaylist(oid, newName);
            if (ownerChanged)
                Roon.setPlaylistOwner(oid, newOwner);
            if (folderChanged)
                Roon.movePlaylist(oid, newFolder);
            close();
        }
        customFooterActions: [
            Kirigami.Action {
                text: "Save a local copy"
                icon.name: "edit-copy"
                visible: editDialog.readOnly
                onTriggered: { Roon.muse("clonePlaylistToLocal", { oid: editDialog.oid }); editDialog.close(); }
            },
            Kirigami.Action {
                text: "Delete playlist"
                icon.name: "edit-delete"
                visible: !!editDialog.row.deletable
                onTriggered: { const id = editDialog.oid, t = editDialog.row.title || ""; editDialog.close(); root.confirmDeletePlaylist(id, t); }
            },
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: editDialog.close() },
            Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: editDialog.changed; onTriggered: editDialog.save() }
        ]
        onOpened: { editName.forceActiveFocus(); editName.selectAll(); }
        Kirigami.FormLayout {
            Kirigami.InlineMessage {
                Kirigami.FormData.isSection: true
                Layout.fillWidth: true
                visible: !!editDialog.extras.coverError
                type: Kirigami.MessageType.Error
                text: editDialog.extras.coverError || ""
            }
            Kirigami.InlineMessage {
                Kirigami.FormData.isSection: true
                Layout.fillWidth: true
                visible: editDialog.readOnly && !!editDialog.extras.readOnlyNote
                type: Kirigami.MessageType.Information
                text: editDialog.extras.readOnlyNote || ""
            }
            NameField { id: editName; Kirigami.FormData.label: "Rename playlist:"; enabled: !editDialog.readOnly; onAccepted: if (editDialog.changed) editDialog.save() }
            RowLayout {
                visible: editDialog.coverOk
                Kirigami.FormData.label: "Playlist image:"
                spacing: Kirigami.Units.smallSpacing
                CoverImage {
                    visible: editDialog.hasCover
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                    Layout.preferredHeight: Layout.preferredWidth
                    imageKey: editDialog.extras.cover || ""
                    requestSize: 160
                }
                Controls.Button { text: editDialog.hasCover ? "Change image" : "Add image"; icon.name: "insert-image"; onClicked: coverPicker.open() }
                Controls.Button { visible: editDialog.hasCover; text: "Remove image"; icon.name: "edit-delete"; onClicked: Roon.muse("playlistCover", { oid: editDialog.oid, remove: true }) }
            }
            FileDialog {
                id: coverPicker
                title: "Playlist image"
                nameFilters: ["Images (*.png *.jpg *.jpeg)"]
                onAccepted: Roon.muse("playlistCover", { oid: editDialog.oid, path: selectedFile.toString().replace(/^file:\/\//, "") })
            }
            Controls.ComboBox {
                id: ownerBox
                Kirigami.FormData.label: "Owner:"
                implicitWidth: Kirigami.Units.gridUnit * 14   // a fixed width: Breeze's ComboBox width loops with the FormLayout otherwise
                Layout.fillWidth: true
                model: editDialog.ownerOptions
                textRole: "name"
            }
            Controls.ComboBox {
                id: folderBox
                visible: editDialog.folderOptions.length > 1
                Kirigami.FormData.label: "Folder:"
                implicitWidth: Kirigami.Units.gridUnit * 14
                Layout.fillWidth: true
                model: editDialog.folderOptions
                textRole: "name"
            }
        }
    }

    // --- New / Rename folder ----------------------------------------------------------------
    SheetDialog {
        id: folderDialog
        property string editId: ""
        property string parentId: ""
        title: editId !== "" ? "Rename folder" : "New folder"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        function save() {
            const n = folderName.text.trim();
            if (n === "")
                return;
            if (editId !== "")
                Roon.renamePlaylistFolder(editId, n);
            else
                Roon.createPlaylistFolder(n, parentId);
            close();
        }
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: folderDialog.close() },
            Kirigami.Action {
                text: folderDialog.editId !== "" ? "Save" : "Create"
                icon.name: folderDialog.editId !== "" ? "document-save" : "folder-new"
                enabled: folderName.text.trim() !== ""
                onTriggered: folderDialog.save()
            }
        ]
        onOpened: { folderName.forceActiveFocus(); folderName.selectAll(); }
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            NameField { id: folderName; onAccepted: folderDialog.save() }
        }
    }

    // --- Move playlist to a folder ----------------------------------------------------------
    SheetDialog {
        id: moveDialog
        property string oid: ""
        property var row: ({})
        title: "Move playlist"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: 0
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: moveDialog.close() }]
        ColumnLayout {
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: "Choose a folder for \"" + (moveDialog.row.title || "") + "\"."
            }
            Controls.ItemDelegate {
                Layout.fillWidth: true
                icon.name: "view-media-playlist"
                text: "My Playlists (top level)"
                highlighted: (moveDialog.row.folderId || "") === ""
                onClicked: { Roon.movePlaylist(moveDialog.oid, ""); moveDialog.close(); }
            }
            Repeater {
                model: dlg.customFolders()
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    icon.name: "folder"
                    text: modelData.name || ""
                    highlighted: (moveDialog.row.folderId || "") === modelData.id
                    onClicked: { Roon.movePlaylist(moveDialog.oid, modelData.id); moveDialog.close(); }
                }
            }
        }
    }

    // --- New Smart Playlist (Roon: Tracks or Albums) ----------------------------------------
    SheetDialog {
        id: smartDialog
        property string mode: "pick"   // pick | tracks | albums
        title: "New Smart Playlist"
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: mode === "pick" ? 0 : Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: smartDialog.mode === "tracks" ? "Back" : "Cancel"
                icon.name: smartDialog.mode === "tracks" ? "go-previous" : "dialog-cancel"
                onTriggered: smartDialog.mode === "tracks" ? (smartDialog.mode = "pick") : smartDialog.close()
            },
            Kirigami.Action {
                text: "Create"
                icon.name: "list-add"
                visible: smartDialog.mode !== "pick"
                enabled: smartName.text.trim() !== ""
                onTriggered: {
                    if (smartDialog.mode === "tracks")
                        Roon.createTrackSmartPlaylist(smartName.text.trim(), smartFilter.text.trim(), smartFavorites.checked);
                    else if (smartDialog.mode === "trackview")
                        Roon.createSmartPlaylist(smartName.text.trim(), "tracks");
                    else
                        Roon.createSmartPlaylist(smartName.text.trim());
                    smartDialog.close();
                }
            }
        ]
        ColumnLayout {
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: smartDialog.mode === "pick" ? Kirigami.Units.largeSpacing : 0
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: smartDialog.mode === "pick" ? "Smart Playlists can be made from tracks or albums. Pick one to get started."
                    : smartDialog.mode === "tracks" ? "Tracks matching these criteria will automatically stay in this playlist."
                    : smartDialog.mode === "trackview" ? "Tracks matching the criteria you chose in Focus."
                    : "Albums matching the criteria you chose in Focus."
            }
            Controls.ItemDelegate {
                visible: smartDialog.mode === "pick"
                Layout.fillWidth: true
                icon.name: "media-optical-audio"
                text: "Albums"
                onClicked: {
                    smartDialog.close();
                    const p = root.showPage("albums");
                    if (p && p.openFocus)
                        p.openFocus();
                }
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: "Opens My Albums with Focus, where you pick the criteria and save the Smart Playlist."
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.ItemDelegate {
                visible: smartDialog.mode === "pick"
                Layout.fillWidth: true
                icon.name: "audio-x-generic"
                text: "Tracks"
                onClicked: {
                    smartDialog.close();
                    const p = root.showPage("tracks");
                    if (p && p.openFocus)
                        p.openFocus();
                }
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: "Opens My Tracks with Focus, where you pick the criteria and save the Smart Playlist."
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            ColumnLayout {
                visible: smartDialog.mode !== "pick"
                spacing: Kirigami.Units.smallSpacing
                Layout.fillWidth: true
                Controls.Label { text: "Name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                NameField { id: smartName }
                Controls.Label { visible: smartDialog.mode === "tracks"; text: "Text filter (optional)"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                NameField { id: smartFilter; visible: smartDialog.mode === "tracks"; placeholderText: "" }
                Controls.Switch { id: smartFavorites; visible: smartDialog.mode === "tracks"; text: "Favorites only" }
            }
        }
    }
}
