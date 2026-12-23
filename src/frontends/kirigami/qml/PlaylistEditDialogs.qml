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
        smartDialog.chips = appliedCriteria || [];
        smartDialog.focusPage = page === "tracks" ? "tracks" : "albums";
        smartDialog.error = "";
        smartName.text = "";
        smartFilter.text = "";
        smartFavorites.checked = false;
        smartDialog.open();
    }
    function openCreateFolder(parentId) {
        folderDialog.editId = "";
        folderDialog.parentId = parentId || "";
        folderDialog.error = "";
        folderName.text = "";
        folderDialog.open();
    }
    function openRenameFolder(folderId, curName) {
        folderDialog.editId = folderId || "";
        folderDialog.parentId = "";
        folderDialog.error = "";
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
    // Roon's one folder browser for three jobs (dialog_playlist_folder_browser): "Move playlist" and "Copy playlist".
    function openMovePlaylist(oid) { folderBrowser.openPlaylist(oid, "playlist"); }
    function openCopyPlaylist(oid) { folderBrowser.openPlaylist(oid, "copy"); }
    MoveFolderDialog { id: folderBrowser }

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
        footerActions: [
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
        readonly property bool ownerChanged: Roon.features.playlistTools && newOwner !== (row.owner || "")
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
        footerActions: [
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
                visible: Roon.features.playlistTools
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

    // --- New / Rename folder (dialog_new_folder_or_rename, LB-99) ------------------------------
    // The header is the folder's path with arrows, the root shown as "Playlists" and, for a new folder, the current path plus
    // "New Folder"; a "Name" input (Enter saves), "Save" and "Cancel", and Roon's error banner with a close glyph.
    SheetDialog {
        id: folderDialog
        property string editId: ""
        property string parentId: ""
        property string error: ""
        readonly property var all: Roon.playlistFolders || []
        function byId(id) { return all.find(f => f.id === id) || null; }
        // The names from the root down: the parent folders, then the folder being renamed or "New Folder".
        function pathNames() {
            const out = [];
            let f = byId(editId !== "" ? editId : parentId);
            for (let guard = 0; f && guard < 12; guard++) {
                out.unshift(f.name);
                f = f.parentId ? byId(f.parentId) : null;
            }
            out.unshift("Playlists");
            if (editId === "")
                out.push("New Folder");
            return out;
        }
        title: editId !== "" ? "Rename folder" : "New folder"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        function save() {
            const n = folderName.text.trim();
            if (n === "") {
                error = "Enter a valid name";
                return;
            }
            if (editId !== "") {
                const f = byId(editId);
                if (f && !f.custom) {
                    error = "This folder cannot be renamed";
                    return;
                }
                Roon.renamePlaylistFolder(editId, n);
            } else {
                const par = byId(parentId);
                if (par && !par.custom) {
                    error = "This folder does not support sub-folders";
                    return;
                }
                Roon.createPlaylistFolder(n, parentId);
            }
            // Roon keeps the dialog open and shows the Core's answer in the banner; callResult closes it on ok.
            waitSeq = Number((Roon.callResult || {}).seq) || 0;
            waiting = true;
        }
        property bool waiting: false
        property int waitSeq: 0
        Connections {
            target: Roon
            enabled: folderDialog.waiting
            function onCallResultChanged() {
                const r = Roon.callResult || ({});
                if ((r.call !== "createPlaylistFolder" && r.call !== "renamePlaylistFolder") || (Number(r.seq) || 0) <= folderDialog.waitSeq)
                    return;
                folderDialog.waiting = false;
                if (r.ok)
                    folderDialog.close();
                else
                    folderDialog.error = r.text || "There was an Unexpected error: " + (r.status || "");
            }
        }
        onClosed: waiting = false
        footerActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: folderDialog.close() },
            Kirigami.Action { text: "Save"; icon.name: "document-save"; onTriggered: folderDialog.save() }
        ]
        onOpened: { folderName.forceActiveFocus(); folderName.selectAll(); }
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: folderDialog.visible ? folderDialog.pathNames() : []
                    delegate: Row {
                        id: seg
                        required property string modelData
                        required property int index
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            visible: seg.index > 0
                            width: Kirigami.Units.iconSizes.small
                            height: width
                            source: "go-next"
                            isMask: true
                            color: Kirigami.Theme.disabledTextColor
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Controls.Label {
                            text: seg.modelData
                            font.weight: seg.index === folderDialog.pathNames().length - 1 ? Font.DemiBold : Font.Normal
                            color: seg.index === folderDialog.pathNames().length - 1 ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
            // Roon's error banner: the message and a close glyph.
            Rectangle {
                visible: folderDialog.error !== ""
                Layout.fillWidth: true
                implicitHeight: errRow.implicitHeight + Kirigami.Units.smallSpacing * 2
                radius: Kirigami.Units.cornerRadius
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.negativeTextColor, 0.16)
                border.width: 1
                border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.negativeTextColor, 0.5)
                RowLayout {
                    id: errRow
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.smallSpacing
                    Controls.Label { Layout.fillWidth: true; text: folderDialog.error; wrapMode: Text.Wrap; color: Kirigami.Theme.negativeTextColor }
                    Controls.ToolButton {
                        icon.name: "window-close-symbolic"
                        text: "Close"
                        display: Controls.AbstractButton.IconOnly
                        onClicked: folderDialog.error = ""
                    }
                }
            }
            Controls.Label { text: "Name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            NameField { id: folderName; onAccepted: folderDialog.save(); onTextEdited: folderDialog.error = "" }
        }
    }

    // --- New Smart Playlist (Roon: Tracks or Albums) ----------------------------------------
    SheetDialog {
        id: smartDialog
        property string mode: "pick"   // pick | tracks | albums
        property var chips: []         // the applied Focus values (popup_create_playlist_smart's summary)
        property string focusPage: "albums"
        property string error: ""
        // "Sorted by ..." as Roon's focus summary words it (focus.broo:2374-2414).
        function sortText() {
            const k = (Roon.sorts[focusPage] || ({})).key || "";
            const names = { artist: "artist", most_played: "most played", added: "date added", date: "release date", title: focusPage === "tracks" ? "track name" : "album title",
                            random: "random", length: "length", album_artist: "album artist", composer: "composer", album: "album", dynamic_range: "dynamic range",
                            plays: "play count", last_played: "last played", path: "path", track_number: "track number", format: "format" };
            return names[k] ? "Sorted by " + names[k] : "";
        }
        function create() {
            const n = smartName.text.trim();
            if (n === "") {
                error = "Enter a valid name";
                return;
            }
            if (mode === "tracks")
                Roon.createTrackSmartPlaylist(n, smartFilter.text.trim(), smartFavorites.checked);
            else if (mode === "trackview")
                Roon.createSmartPlaylist(n, "tracks");
            else
                Roon.createSmartPlaylist(n);
            if (mode === "tracks") {
                close();
                return;
            }
            // The views' Create: Roon keeps the dialog open and shows the Core's answer; callResult closes it on ok.
            waitSeq = Number((Roon.callResult || {}).seq) || 0;
            waiting = true;
        }
        property bool waiting: false
        property int waitSeq: 0
        Connections {
            target: Roon
            enabled: smartDialog.waiting
            function onCallResultChanged() {
                const r = Roon.callResult || ({});
                if (r.call !== "createSmartPlaylist" || (Number(r.seq) || 0) <= smartDialog.waitSeq)
                    return;
                smartDialog.waiting = false;
                if (r.ok)
                    smartDialog.close();
                else
                    smartDialog.error = r.text || "There was an Unexpected error: " + (r.status || "");
            }
        }
        onClosed: waiting = false
        title: "New Smart Playlist"
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: mode === "pick" ? 0 : Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        footerActions: [
            Kirigami.Action {
                text: smartDialog.mode === "tracks" ? "Back" : "Cancel"
                icon.name: smartDialog.mode === "tracks" ? "go-previous" : "dialog-cancel"
                onTriggered: smartDialog.mode === "tracks" ? (smartDialog.mode = "pick") : smartDialog.close()
            },
            Kirigami.Action {
                text: "Create"
                icon.name: "list-add"
                visible: smartDialog.mode !== "pick"
                onTriggered: smartDialog.create()
            }
        ]
        ColumnLayout {
            spacing: 0
            Controls.Label {
                visible: text !== ""
                Layout.fillWidth: true
                Layout.margins: smartDialog.mode === "pick" ? Kirigami.Units.largeSpacing : 0
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: smartDialog.mode === "pick" ? "Smart Playlists can be made from tracks or albums. Pick one to get started."
                    : smartDialog.mode === "tracks" ? "Tracks matching these criteria will automatically stay in this playlist."
                    : ""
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
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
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
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Opens My Tracks with Focus, where you pick the criteria and save the Smart Playlist."
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            // The summary card: ALBUM FOCUS / TRACK FOCUS, the values as bold chips ("Not " before the ones left out), the sort,
            // and "Edit Focus" back to the browser.
            Rectangle {
                visible: smartDialog.mode === "albums" || smartDialog.mode === "trackview"
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                implicitHeight: card.implicitHeight + Kirigami.Units.largeSpacing * 2
                radius: Kirigami.Units.cornerRadius * 2
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
                border.width: 1
                border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.12)
                ColumnLayout {
                    id: card
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: smartDialog.focusPage === "tracks" ? "TRACK FOCUS" : "ALBUM FOCUS"
                        font.pointSize: Ui.smallFont.pointSize
                        font.weight: Font.Bold
                        font.letterSpacing: 0.8
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: smartDialog.chips
                            delegate: Controls.Label {
                                required property var modelData
                                text: (modelData.exclude ? "Not " : "") + (modelData.text || "")
                                font.weight: Font.Bold
                            }
                        }
                        Controls.Label { visible: smartDialog.sortText() !== ""; text: smartDialog.sortText(); color: Kirigami.Theme.disabledTextColor }
                    }
                    Kirigami.LinkButton {
                        text: "Edit Focus"
                        onClicked: {
                            smartDialog.close();
                            const p = root.showPage(smartDialog.focusPage);
                            if (p && p.openFocus)
                                p.openFocus();
                        }
                    }
                }
            }
            // Roon's error banner: the message and a close glyph.
            Rectangle {
                visible: smartDialog.error !== "" && smartDialog.mode !== "pick"
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                implicitHeight: smartErr.implicitHeight + Kirigami.Units.smallSpacing * 2
                radius: Kirigami.Units.cornerRadius
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.negativeTextColor, 0.16)
                border.width: 1
                border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.negativeTextColor, 0.5)
                RowLayout {
                    id: smartErr
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.smallSpacing
                    Controls.Label { Layout.fillWidth: true; text: smartDialog.error; wrapMode: Text.Wrap; color: Kirigami.Theme.negativeTextColor }
                    Controls.ToolButton {
                        icon.name: "window-close-symbolic"
                        text: "Close"
                        display: Controls.AbstractButton.IconOnly
                        onClicked: smartDialog.error = ""
                    }
                }
            }
            ColumnLayout {
                visible: smartDialog.mode !== "pick"
                spacing: Kirigami.Units.smallSpacing
                Layout.fillWidth: true
                Controls.Label { text: "Name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                NameField { id: smartName; onAccepted: smartDialog.create(); onTextEdited: smartDialog.error = "" }
                Controls.Label { visible: smartDialog.mode === "tracks"; text: "Text filter (optional)"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                NameField { id: smartFilter; visible: smartDialog.mode === "tracks"; placeholderText: "" }
                Controls.Switch { id: smartFavorites; visible: smartDialog.mode === "tracks"; text: "Favorites only" }
            }
        }
    }
}
