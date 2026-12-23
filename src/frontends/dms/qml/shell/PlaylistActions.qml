import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom

// Roon's playlist actions, shared by My Playlists, the rail and a playlist page:
// "Create playlist" (popup_create_playlist: name, Cancel / Create), "Edit playlist"
// (rename, with Delete), the delete confirmation in Roon's words, and a playlist's ⋯
// menu (header with cover, name and track count; Edit..., Delete playlist).
// The calls themselves are Roon.createPlaylist / renamePlaylist / deletePlaylist.
Item {
    id: root
    anchors.fill: parent
    signal openAlbumsFocus

    function newPlaylist() {
        createName.text = "";
        createDialog.open();
    }
    function newSmartPlaylist() {
        smartMode = "pick";
        smartTrackName.text = "";
        smartTrackFilter.text = "";
        smartTrackFavs = false;
        smartPickerDialog.open();
    }
    function newFolder(parentId) {
        folderParentId = parentId || "";
        folderEditId = "";
        folderName.text = "";
        folderDialog.open();
    }
    function renameFolder(folderId, oldName) {
        folderParentId = "";
        folderEditId = folderId || "";
        folderName.text = oldName || "";
        folderDialog.open();
    }
    // Roon's dialog_playlist_folder_browser: "Move playlist" (Move here) or "Copy playlist" (Copy here, with a name).
    property string moveMode: "move"
    property string moveTarget: ""
    function move(oid, mode) {
        root.subject = Roon.playlistRow(oid);
        root.moveMode = mode === "copy" && !root.subject.smart ? "copy" : "move";
        root.moveTarget = root.subject.folderId || "";
        copyName.text = (root.subject.title || "") + " (copy)";
        moveDialog.open();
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
        editName.text = root.subject.title || "";
        editOwner = root.subject.owner || "";
        editFolder = root.subject.folderId || "";
        editDialog.open();
    }
    function confirmDelete(oid) {
        root.subject = Roon.playlistRow(oid);
        deleteDialog.open();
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
    // withPlay: the play options too (a row's ⋯; a playlist page has its Play split instead).
    function openMenu(oid, anchorItem, withPlay) {
        root.subject = Roon.playlistRow(oid);
        menu.withPlay = !!withPlay;
        // Open from the button's left edge when the menu fits there, else end at its right edge.
        const p = anchorItem.mapToItem(root, 0, anchorItem.height);
        const fitsRight = p.x + menu.width <= root.width - menu.margins;
        menu.x = Math.max(menu.margins, fitsRight ? p.x : p.x + anchorItem.width - menu.width);
        menu.y = Math.max(menu.margins, Math.min(p.y + Ui.spacingXS, root.height - menu.implicitHeight - menu.margins));
        menu.open();
    }

    property var subject: ({})

    // --- shared pieces -------------------------------------------------------------------
    component Dialog_: Popup {
        modal: true
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        width: Math.min(480, parent ? parent.width - 48 : 480)
        padding: Ui.spacingXL
        background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
        Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
                NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
            }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
        }
    }
    component NameField: Rectangle {
        property alias input: field
        property alias text: field.text
        signal accepted
        width: parent ? parent.width : 0
        height: 48
        radius: Theme.radius("xs")
        color: Theme.surfaceContainerHighest
        border.width: field.activeFocus ? 2 : 0
        border.color: Theme.primary
        TextInput {
            id: field
            anchors.fill: parent
            anchors.leftMargin: Ui.spacingL
            anchors.rightMargin: Ui.spacingL
            verticalAlignment: TextInput.AlignVCenter
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeLarge
            color: Theme.onSurface
            selectByMouse: true
            selectionColor: Theme.primaryContainer
            selectedTextColor: Theme.onPrimaryContainer
            clip: true
            onAccepted: parent.accepted()
        }
    }

    // --- Create playlist -----------------------------------------------------------------
    Dialog_ {
        id: createDialog
        onOpened: createName.input.forceActiveFocus()
        function create() {
            if (createName.text.trim() === "")
                return;
            Roon.createPlaylist(createName.text.trim());
            close();
        }
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Create playlist"; font.pixelSize: Ui.fontSizeXXLarge }
            Column {
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NameField { id: createName; onAccepted: createDialog.create() }
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.spacingS
                DButton { variant: "text"; text: "Cancel"; onClicked: createDialog.close() }
                DButton { variant: "text"; text: "Create"; enabled: createName.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: createDialog.create() }
            }
        }
    }

    // --- Edit playlist (name, owner/shared, folder, Delete) --------------------------------
    Dialog_ {
        id: editDialog
        onOpened: { editName.input.forceActiveFocus(); editName.input.selectAll(); }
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
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Edit playlist"; font.pixelSize: Ui.fontSizeXXLarge }
            Column {
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NameField { id: editName; onAccepted: editDialog.save() }
            }
            Column {
                visible: Roon.features.playlistTools
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Owner"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    DChip {
                        text: "Shared (all profiles)"
                        selected: root.editOwner === ""
                        onClicked: root.editOwner = ""
                    }
                    Repeater {
                        model: Roon.profiles || []
                        delegate: DChip {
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
                spacing: Ui.spacingXS
                StyledText { text: "Folder"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    DChip {
                        text: "My Playlists"
                        selected: root.editFolder === ""
                        onClicked: root.editFolder = ""
                    }
                    Repeater {
                        model: root.customFolders()
                        delegate: DChip {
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
                spacing: Ui.spacingXS
                StyledText { visible: !!parent.ex.supportsCover; text: "Playlist image"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                Row {
                    visible: !!parent.ex.supportsCover && !parent.ex.readOnly
                    spacing: Ui.spacingS
                    DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: parent.parent.ex.hasCustomCover ? "Change image" : "Add image"; onClicked: if (!Ui.sandboxed) playlistCoverFile.open() }
                    DButton { visible: !!parent.parent.ex.hasCustomCover; variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Remove image"; onClicked: Roon.muse("playlistCover", { oid: root.subject.oid, remove: true }) }
                }
                StyledText { visible: !!parent.ex.coverError; width: parent.width; text: parent.ex.coverError || ""; color: Theme.error; wrapMode: Text.WordWrap }
                StyledText { visible: !!parent.ex.readOnlyNote; width: parent.width; text: parent.ex.readOnlyNote || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap }
                DButton { visible: !!parent.ex.readOnly; variant: "tonal"; text: "Save a local copy"; onClicked: { Roon.muse("clonePlaylistToLocal", { oid: root.subject.oid }); editDialog.close(); } }
                FileDialog {
                    id: playlistCoverFile
                    nameFilters: ["Images (*.png *.jpg *.jpeg)"]
                    onAccepted: Roon.muse("playlistCover", { oid: root.subject.oid, path: selectedFile.toString().replace(/^file:\/\//, "") })
                }
            }
            Item {
                width: parent.width
                height: Ui.buttonHeightS
                DButton {
                    visible: !!root.subject.deletable
                    variant: "text"
                    text: "Delete playlist"
                    anchors.left: parent.left
                    anchors.leftMargin: -Ui.spacingL   // text button: the label lines up with the text above
                    onClicked: { editDialog.close(); deleteDialog.open(); }
                }
                Row {
                    anchors.right: parent.right
                    spacing: Ui.spacingS
                    DButton { variant: "text"; text: "Cancel"; onClicked: editDialog.close() }
                    DButton { variant: "text"; text: "Save"; enabled: editDialog.changed; opacity: enabled ? 1 : 0.38; onClicked: editDialog.save() }
                }
            }
        }
    }

    // --- New / Rename folder -------------------------------------------------------------
    Dialog_ {
        id: folderDialog
        property string problem: ""
        onOpened: { problem = ""; folderWatch.disarm(); folderName.input.forceActiveFocus(); folderName.input.selectAll(); }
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
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: root.folderEditId !== "" ? "Rename folder" : "New folder"; font.pixelSize: Ui.fontSizeXXLarge }
            // The folder's path (path_arrow): Playlists > ... > the folder, or "New Folder" for a new one.
            Flow {
                width: parent.width
                spacing: Ui.spacingXS
                Repeater {
                    model: root.folderPath().concat([root.folderEditId !== "" ? (folderName.text || "") : "New Folder"])
                    delegate: Row {
                        required property string modelData
                        required property int index
                        spacing: Ui.spacingXS
                        DIcon { visible: index > 0; name: "chevron_right"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                        StyledText { text: modelData; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
            }
            Column {
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NameField { id: folderName; onAccepted: folderDialog.save() }
            }
            StyledText { visible: folderDialog.problem !== ""; width: parent.width; text: folderDialog.problem; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            Row {
                anchors.right: parent.right
                spacing: Ui.spacingS
                DButton { variant: "text"; text: "Cancel"; onClicked: folderDialog.close() }
                DButton { variant: "text"; text: root.folderEditId !== "" ? "Save" : "Create"; enabled: folderName.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: folderDialog.save() }
            }
        }
    }

    // --- Move or copy a playlist (dialog_playlist_folder_browser) -------------------------
    Dialog_ {
        id: moveDialog
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: root.moveMode === "copy" ? "Copy playlist" : "Move playlist"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText {
                width: parent.width
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: "Choose a folder for \"" + (root.subject.title || "") + "\"."
            }
            // The copy's name (a smart playlist can only be moved).
            Column {
                visible: root.moveMode === "copy"
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NameField { id: copyName }
            }
            DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; iconName: "create_new_folder"; text: "New folder"; onClicked: { moveDialog.close(); root.newFolder(root.moveTarget); } }
            FolderTree {
                width: parent.width
                selected: root.moveTarget
                onPicked: id => root.moveTarget = id
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.spacingS
                DButton { variant: "text"; text: "Cancel"; onClicked: moveDialog.close() }
                DButton {
                    variant: "filled"
                    text: root.moveMode === "copy" ? "Copy here" : "Move here"
                    enabled: root.moveMode === "copy" ? copyName.text.trim() !== "" : root.moveTarget !== (root.subject.folderId || "")
                    onClicked: {
                        if (root.moveMode === "copy") Roon.muse("copyPlaylistToFolder", { oid: root.subject.oid, name: copyName.text.trim(), folder: root.moveTarget });
                        else Roon.movePlaylist(root.subject.oid, root.moveTarget);
                        moveDialog.close();
                    }
                }
            }
        }
    }

    // --- New Smart Playlist picker (Roon: Tracks or Albums) ------------------------------
    Dialog_ {
        id: smartPickerDialog
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "New Smart Playlist"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText {
                width: parent.width
                color: Theme.onSurfaceVariant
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
                    width: parent.width; height: Math.max(72, spAlbIcText.implicitHeight + Ui.spacingM * 2); first: true; restColor: Theme.surfaceContainerLow
                    onClicked: { smartPickerDialog.close(); root.openAlbumsFocus(); }
                    DIcon { id: spAlbIc; anchors.verticalCenter: parent.verticalCenter; name: "album"; color: Theme.primary }
                    Column {
                        id: spAlbIcText
                        anchors.left: spAlbIc.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: "Albums"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                        // wraps in a narrow dialog instead of running past the row's edge
                        StyledText { width: parent.width; text: "Open My Albums Focus to build criteria and save a Smart Playlist."; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                }
                ListRow {
                    width: parent.width; height: Math.max(72, spTrkIcText.implicitHeight + Ui.spacingM * 2); last: true; restColor: Theme.surfaceContainerLow
                    onClicked: { root.smartMode = "tracks"; smartTrackName.input.forceActiveFocus(); }
                    DIcon { id: spTrkIc; anchors.verticalCenter: parent.verticalCenter; name: "music_note"; color: Theme.primary }
                    Column {
                        id: spTrkIcText
                        anchors.left: spTrkIc.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: "Tracks"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                        // wraps in a narrow dialog instead of running past the row's edge
                        StyledText { width: parent.width; text: "Create a dynamic track playlist from favourites or a text filter."; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                }
            }
            Column {
                visible: root.smartMode === "tracks"
                width: parent.width
                spacing: Ui.spacingM
                Column {
                    width: parent.width; spacing: Ui.spacingXS
                    StyledText { text: "Name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    NameField { id: smartTrackName }
                }
                Column {
                    width: parent.width; spacing: Ui.spacingXS
                    StyledText { text: "Text filter (optional)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    NameField { id: smartTrackFilter }
                }
                ListRow {
                    width: parent.width; height: 56; first: true; last: true; restColor: Theme.surfaceContainerLow
                    onClicked: root.smartTrackFavs = !root.smartTrackFavs
                    StyledText { anchors.verticalCenter: parent.verticalCenter; text: "Favourites only" }
                    DToggle { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: root.smartTrackFavs; onToggled: on => root.smartTrackFavs = on }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.spacingS
                DButton { variant: "text"; text: root.smartMode === "tracks" ? "Back" : "Cancel"; onClicked: root.smartMode === "tracks" ? (root.smartMode = "pick") : smartPickerDialog.close() }
                DButton {
                    visible: root.smartMode === "tracks"
                    text: "Create"
                    enabled: smartTrackName.text.trim() !== ""
                    onClicked: {
                        Roon.createTrackSmartPlaylist(smartTrackName.text.trim(), smartTrackFilter.text.trim(), root.smartTrackFavs);
                        smartPickerDialog.close();
                    }
                }
            }
        }
    }

    // --- Delete confirmation (Roon's text) -----------------------------------------------
    Dialog_ {
        id: deleteDialog
        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Delete playlist"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText {
                width: parent.width
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                color: Theme.onSurfaceVariant
                // Roon's text (its stray capital in "Permanently" left out).
                text: "Are you sure you want to delete the playlist \"" + (root.subject.title || "") + "\"? Playlists from your hard drive will be permanently deleted. Playlists from streaming services will be removed from that service."
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.spacingS
                DButton { variant: "text"; text: "Cancel"; onClicked: deleteDialog.close() }
                DButton { variant: "text"; text: "Delete"; onClicked: { Roon.deletePlaylist(root.subject.oid); deleteDialog.close(); } }
            }
        }
    }

    // --- A playlist's ⋯ menu ---------------------------------------------------------------
    Popup {
        id: menu
        focus: true
        property bool withPlay: false
        width: 300
        padding: Ui.spacingXS
        margins: Ui.spacingS
        background: Rectangle {
            color: Theme.surfaceContainerLow
            radius: Theme.radius("l")
            border.width: 1
            border.color: Theme.withAlpha(Theme.outlineVariant, 0.5)
        }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
            NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial }
        }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects } }

        component MenuItem_: Rectangle {
            id: mi
            property string icon
            property string text
            signal clicked
            width: parent ? parent.width : 0
            height: 44
            radius: Theme.radius("xs")
            color: "transparent"
            StateLayer { radius: mi.radius; hovered: mia.containsMouse && mi.enabled; pressed: mia.pressed }
            Row {
                anchors.left: parent.left
                anchors.leftMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingM
                opacity: mi.enabled ? 1 : 0.38
                DIcon { name: mi.icon; size: Ui.iconSizeMedium; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                StyledText { text: mi.text; anchors.verticalCenter: parent.verticalCenter }
            }
            MouseArea { id: mia; anchors.fill: parent; enabled: mi.enabled; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: mi.clicked() }
        }
        component Divider: Rectangle { width: parent ? parent.width : 0; height: 1; color: Theme.outlineVariant; opacity: 0.6 }

        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            spacing: 2
            Row {
                width: parent.width
                padding: Ui.spacingS
                spacing: Ui.spacingM
                Rectangle {
                    width: 48; height: 48
                    radius: Theme.radius("s")
                    color: root.subject.smart ? Theme.tertiaryContainer : Theme.secondaryContainer
                    DIcon {
                        anchors.centerIn: parent
                        name: root.subject.smart ? "auto_awesome_motion" : "queue_music"
                        color: root.subject.smart ? Theme.onTertiaryContainer : Theme.onSecondaryContainer
                    }
                    CoverArt {
                        anchors.fill: parent
                        visible: !!root.subject.image
                        imageKey: root.subject.image || ""
                        radius: Theme.radius("s")
                        requestSize: 96
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: menu.width - 48 - Ui.spacingM - Ui.spacingS * 2 - menu.padding * 2
                    StyledText { width: parent.width; text: root.subject.title || ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    StyledText {
                        width: parent.width
                        text: root.subject.tracks === 1 ? "1 track" : (root.subject.tracks || 0) + " tracks"
                        color: Theme.onSurfaceVariant
                    }
                }
            }
            Divider { visible: menu.withPlay }
            MenuItem_ { visible: menu.withPlay; icon: "play_arrow"; text: "Play now"; onClicked: { menu.close(); Roon.playPlaylist("now", "", root.subject.oid); } }
            MenuItem_ { visible: menu.withPlay; icon: "shuffle"; text: "Shuffle"; onClicked: { menu.close(); Roon.playPlaylist("shuffle", "", root.subject.oid); } }
            MenuItem_ { visible: menu.withPlay; icon: "playlist_play"; text: "Add next"; onClicked: { menu.close(); Roon.playPlaylist("next", "", root.subject.oid); } }
            MenuItem_ { visible: menu.withPlay; icon: "queue_music"; text: "Queue"; onClicked: { menu.close(); Roon.playPlaylist("queue", "", root.subject.oid); } }
            Divider {}
            MenuItem_ {
                icon: "edit"
                text: "Edit..."
                enabled: !!root.subject.editable
                onClicked: { menu.close(); root.edit(root.subject.oid); }
            }
            MenuItem_ {
                icon: "delete"
                text: "Delete playlist"
                enabled: !!root.subject.deletable
                onClicked: { menu.close(); root.confirmDelete(root.subject.oid); }
            }
        }
    }
}
