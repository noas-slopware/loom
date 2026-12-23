import QtQuick
import QtQuick.Controls.Basic
import Loom

// My Playlists (Roon [N7]): folder breadcrumbs, sort menu (Name, Track count, Length,
// Date modified), + New (Playlist / Smart Playlist / Folder), Filter, folder tiles
// (TIDAL group tile + custom folders), then the playlists with their ⋯ menus.
Flickable {
    id: root
    signal openPlaylist(string oid)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    signal playlistMenu(string oid, var anchorItem)
    signal newPlaylist
    signal newSmartPlaylist
    signal newFolder(string parentId)
    signal renameFolder(string folderId, string name)
    readonly property real margin: Ui.spacingXL
    readonly property var sort: Roon.playlistsSort
    readonly property var sortNames: ({ name: "Name", tracks: "Track count", length: "Length", modified: "Date modified" })
    property bool filtering: Roon.playlistsFilter !== ""
    // Roon's selection bar on the Playlists browser: count, play, ⋯ and Delete (not on phones, every playlist deletable).
    readonly property alias sel: plSel
    readonly property bool selecting: plSel.active
    SelectionState {
        id: plSel
        surface: "playlists"; kind: "playlist"; context: "grid"
        loadedRows: function () { const out = []; for (let i = 0; i < Roon.playlists.count; i++) { const r = Roon.playlists.get(i); if (r && r.oid) out.push({ key: String(r.oid), row: { oid: String(r.oid) } }); } return out; }
    }
    function closeSelection() { plSel.close(); }
    function shotPick(n) { plSel.begin(); for (let i = 0; i < n && i < Roon.playlists.count; i++) { const r = Roon.playlists.get(i); plSel.toggle(String(r.oid), { oid: String(r.oid) }); } }
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: plSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: plSel.selectNone() }
    // The shell's "/" shortcut: show the Filter field (it takes the focus when it appears).
    function focusFilter() { filtering = true; }
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    SmoothWheel {}
    Component.onDestruction: { Roon.playlistsFilter = ""; Roon.playlistFolderId = ""; }

    function currentFolder() {
        const fid = Roon.playlistFolderId;
        if (!fid) return null;
        const list = Roon.playlistFolders || [];
        for (let i = 0; i < list.length; i++)
            if (list[i].id === fid) return list[i];
        return null;
    }
    // The folder's path from the top (an ancestor click goes there) and the folder is "deleted" when it is not in the list.
    function ancestors() {
        const out = [];
        let f = root.currentFolder();
        for (let guard = 0; f && guard < 12; guard++) {
            out.unshift(f);
            f = f.parentId ? root.folderById(f.parentId) : null;
        }
        return out;
    }
    readonly property bool folderGone: Roon.playlistFolderId !== "" && !root.currentFolder() && (Roon.playlistFolders || []).length > 0
    // The Core has no Playlists root folder (PlaylistBrowser.ErrorLoading): Roon's browser says only this.
    readonly property bool loadFailed: Roon.playlistsError === "MissingLibrary"
    function visibleFolders() {
        if (Roon.playlistsFilter !== "") return [];
        const fid = Roon.playlistFolderId;
        const list = Roon.playlistFolders || [], out = [];
        for (let i = 0; i < list.length; i++)
            if ((list[i].parentId || "") === fid) out.push(list[i]);
        // Roon sorts folders by name always (FOLDER_SORT_STRATEGY 'NameA'), its own folders before the restricted ones.
        out.sort((a, b) => (!!b.custom - !!a.custom) || String(a.name || "").localeCompare(String(b.name || "")));
        return out;
    }
    // Screenshot hooks (Main.playlistHook).
    function openSortMenu() { sortButton.clicked(); }
    function openNewMenu() { newButton.clicked(); }
    function openRowMenu(i) { const r = lists.itemAt(i); if (r) r.openMore(); }
    function filterBy(text) { root.filtering = true; Roon.playlistsFilter = text; }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingL
        // Breadcrumbs when inside a playlist folder.
        Row {
            visible: Roon.playlistFolderId !== ""
            spacing: Ui.spacingXS
            topPadding: Ui.spacingS
            // The up button (folder_up_button_*) leaves the folder for its parent.
            DIconButton {
                icon: "arrow_upward"; tooltip: "Up"; buttonSize: Ui.buttonHeightXS; iconSize: Ui.iconSizeMedium; variant: "tonal"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: { const cf = root.currentFolder(); Roon.playlistFolderId = cf ? (cf.parentId || "") : ""; }
            }
            DButton {
                variant: "text"
                text: "My Playlists"
                buttonHeight: Ui.buttonHeightXS
                onClicked: Roon.playlistFolderId = ""
            }
            Repeater {
                model: root.ancestors()
                delegate: Row {
                    id: crumb
                    required property var modelData
                    required property int index
                    readonly property bool last: index === root.ancestors().length - 1
                    spacing: Ui.spacingXS
                    anchors.verticalCenter: parent.verticalCenter
                    DIcon { name: "chevron_right"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    DButton {
                        visible: !crumb.last
                        variant: "text"; text: crumb.modelData.name || ""; buttonHeight: Ui.buttonHeightXS
                        onClicked: Roon.playlistFolderId = crumb.modelData.id
                    }
                    StyledText {
                        visible: crumb.last
                        anchors.verticalCenter: parent.verticalCenter
                        text: crumb.modelData.name || ""
                        font.weight: Ui.fontWeightMedium
                        color: Theme.onSurfaceVariant
                    }
                }
            }
        }
        PageHeader {
            title: { const cf = root.currentFolder(); return cf ? cf.name : "My Playlists"; }
            subtitle: {
                const n = lists.count;
                const fc = root.visibleFolders().length;
                if (Roon.playlistFolderId !== "")
                    return n === 1 ? "1 playlist" : n + " playlists";
                const pText = Roon.playlistCount === 1 ? "1 playlist" : Roon.playlistCount + " playlists";
                return fc > 0 ? pText + " · " + fc + (fc === 1 ? " folder" : " folders") : pText;
            }
        }
        Item {
            width: parent.width
            height: Ui.compact ? Ui.buttonHeightXS * 2 + Ui.spacingS : Ui.buttonHeightXS
            DButton {
                id: sortButton
                variant: "tonal"
                text: "By " + root.sortNames[root.sort.key].toLowerCase()
                iconName: "arrow_drop_down"
                iconTrailing: true
                buttonHeight: Ui.buttonHeightXS
                anchors.verticalCenter: Ui.compact ? undefined : parent.verticalCenter
                anchors.top: Ui.compact ? parent.top : undefined
                anchors.topMargin: 0
                onClicked: {
                    const p = sortButton.mapToItem(root, 0, sortButton.height + Ui.spacingXS);
                    sortMenu.x = p.x;
                    sortMenu.y = p.y;
                    sortMenu.open();
                }
            }
            Row {
                id: toolsRow
                anchors.right: Ui.compact ? undefined : parent.right
                anchors.left: Ui.compact ? parent.left : undefined
                anchors.verticalCenter: Ui.compact ? undefined : parent.verticalCenter
                anchors.top: Ui.compact ? parent.top : undefined
                anchors.topMargin: Ui.compact ? Ui.buttonHeightXS + Ui.spacingS : 0
                spacing: Ui.spacingXS
                Rectangle {
                    visible: root.filtering
                    onVisibleChanged: if (visible) filterInput.forceActiveFocus()
                    width: 220
                    height: Ui.buttonHeightXS
                    radius: height / 2
                    color: Theme.surfaceContainerHighest
                    anchors.verticalCenter: parent.verticalCenter
                    TextInput {
                        id: filterInput
                        anchors.fill: parent
                        anchors.leftMargin: Ui.spacingM
                        anchors.rightMargin: Ui.spacingM
                        verticalAlignment: TextInput.AlignVCenter
                        font.family: Theme.fontFamily
                        font.pixelSize: Ui.fontSizeMedium
                        color: Theme.onSurface
                        clip: true
                        text: Roon.playlistsFilter
                        onTextEdited: Roon.playlistsFilter = text
                        Keys.onEscapePressed: { Roon.playlistsFilter = ""; root.filtering = false; }
                    }
                }
                DButton {
                    id: newButton
                    variant: "tonal"; text: "New"; iconName: "add"; buttonHeight: Ui.buttonHeightXS
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: {
                        const p = newButton.mapToItem(root, 0, newButton.height + Ui.spacingXS);
                        newMenu.x = Math.min(p.x, root.width - newMenu.width - Ui.spacingS);
                        newMenu.y = p.y;
                        newMenu.open();
                    }
                }
                DButton {
                    variant: root.selecting ? "filled" : "tonal"
                    text: "Select"
                    iconName: "checklist"
                    buttonHeight: Ui.buttonHeightXS
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: plSel.toggleMode()
                }
                DButton {
                    variant: root.filtering ? "filled" : "tonal"
                    text: "Filter"
                    iconName: "search"
                    buttonHeight: Ui.buttonHeightXS
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: {
                        root.filtering = !root.filtering;
                        if (root.filtering)
                            filterInput.forceActiveFocus();
                        else
                            Roon.playlistsFilter = "";
                    }
                }
            }
        }
        // Folder tiles (TIDAL group tile + custom folders).
        Column {
            visible: folderRepeater.count > 0
            width: parent.width
            spacing: 2
            Repeater {
                id: folderRepeater
                model: root.visibleFolders()
                delegate: ListRow {
                    id: frow
                    required property var modelData
                    required property int index
                    width: col.width
                    height: 72
                    first: index === 0
                    last: index === folderRepeater.count - 1
                    onClicked: Roon.playlistFolderId = frow.modelData.id
                    Rectangle {
                        id: ficon
                        anchors.verticalCenter: parent.verticalCenter
                        width: 48; height: 48
                        radius: Theme.radius("m")
                        // The icon by folderType (desktopplaylistbrowser.broo:148-217): Tidal, Qobuz, KKBox, Imported, iTunes, else a folder.
                        readonly property int ftype: frow.modelData.folderType !== undefined ? frow.modelData.folderType : (frow.modelData.tidal ? 5 : 0)
                        color: ftype === 5 ? Theme.surfaceContainerHighest : Theme.secondaryContainer
                        TidalMark { anchors.centerIn: parent; visible: ficon.ftype === 5; size: 22 }
                        DIcon {
                            anchors.centerIn: parent
                            visible: ficon.ftype !== 5
                            name: ficon.ftype === 6 ? "cloud" : ficon.ftype === 7 ? "cloud_queue" : ficon.ftype === 3 ? "download" : ficon.ftype === 4 ? "library_music" : "folder"
                            color: Theme.onSecondaryContainer
                        }
                    }
                    Column {
                        anchors.left: ficon.right
                        anchors.leftMargin: Ui.spacingL
                        anchors.right: fMore.visible ? fMore.left : parent.right
                        anchors.rightMargin: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: frow.modelData.name || ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                        StyledText {
                            width: parent.width
                            color: Theme.onSurfaceVariant
                            text: (frow.modelData.count || 0) === 1 ? "1 playlist" : (frow.modelData.count || 0) + " playlists"
                        }
                    }
                    DIconButton {
                        id: fMore
                        visible: !!frow.modelData.custom
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "more_horiz"
                        tooltip: "More"
                        onClicked: folderMenu.openAt(fMore, [
                            { text: "Rename...", icon: "edit", action: "rename:" + frow.modelData.id + ":" + frow.modelData.name },
                            { text: "Move...", icon: "drive_file_move", action: "move:" + frow.modelData.id },
                            { text: "Delete...", icon: "delete", action: "delete:" + frow.modelData.id }
                        ])
                    }
                }
            }
        }
        // A folder somebody deleted: Roon's line and a way back to the top.
        Column {
            visible: root.folderGone
            width: parent.width
            spacing: Ui.spacingM
            StyledText { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant; text: "This folder has been deleted. Please select another." }
            DButton { variant: "tonal"; text: "My Playlists"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.playlistFolderId = "" }
        }
        StyledText {
            visible: root.loadFailed
            width: parent.width
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            color: Theme.onSurfaceVariant
            text: "An error has occurred."
        }
        StyledText {
            visible: lists.count === 0 && folderRepeater.count === 0 && !root.folderGone && !root.loadFailed
            width: parent.width
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            color: Theme.onSurfaceVariant
            text: Roon.playlistsFilter !== "" ? "No playlists or folders match \"" + Roon.playlistsFilter + "\""
                : Roon.playlistFolderId !== "" ? "No playlists here yet!. Create a new playlist, or browse to another folder!"
                : "Your playlists will go here. Create one to get started!"
        }
        Column {
            width: parent.width
            spacing: 2
            Repeater {
                id: lists
                model: Roon.playlists
                delegate: ListRow {
                    id: pl
                    required property int index
                    required property string oid
                    required property string title
                    required property string subtitle
                    required property string image
                    required property bool smart
                    required property var images
                    required property bool collage
                    required property bool shared
                    width: col.width
                    height: 80
                    first: index === 0
                    last: index === lists.count - 1
                    readonly property bool ticked: root.selecting && plSel.ticked(pl.oid)
                    selected: ticked
                    selectable: true
                    onClicked: root.selecting ? plSel.toggle(pl.oid, { oid: pl.oid }) : root.openPlaylist(pl.oid)
                    onSelectRequested: { if (!plSel.active) plSel.begin(); plSel.toggle(pl.oid, { oid: pl.oid }); }
                    menuKind: "playlist"
                    menuOid: pl.oid
                    menuHint: ({ title: pl.title, subtitle: pl.subtitle })
                    function openMore() { root.itemMenu("playlist", pl.oid, plMore, { title: pl.title, subtitle: pl.subtitle }); }
                    DCheck {
                        id: plCheck
                        visible: root.selecting
                        width: 40
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        checked: pl.ticked
                        onToggled: plSel.toggle(pl.oid, { oid: pl.oid })
                        Accessible.name: "Select " + pl.title
                    }
                    Rectangle {
                        id: icon
                        anchors.left: parent.left
                        anchors.leftMargin: root.selecting ? 44 : 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: 56; height: 56
                        radius: Theme.radius("m")
                        color: pl.smart ? Theme.tertiaryContainer : Theme.secondaryContainer
                        DIcon { anchors.centerIn: parent; name: pl.smart ? "auto_awesome_motion" : "queue_music"; color: pl.smart ? Theme.onTertiaryContainer : Theme.onSecondaryContainer }
                        CoverArt { anchors.fill: parent; visible: pl.image !== "" && !pl.collage; imageKey: pl.image; radius: Theme.radius("m"); requestSize: 112 }
                        // No custom cover and not exactly one image: Roon's four-quarter collage.
                        Grid {
                            visible: pl.collage && pl.images.length > 0
                            anchors.fill: parent
                            columns: 2
                            Repeater {
                                model: pl.collage ? 4 : 0
                                delegate: CoverArt {
                                    required property int index
                                    width: icon.width / 2; height: icon.height / 2
                                    visible: index < pl.images.length
                                    imageKey: index < pl.images.length ? String(pl.images[index]) : ""
                                    radius: 0
                                    requestSize: 56
                                }
                            }
                        }
                        // matter_global_icon: a playlist with no owner is shared.
                        Rectangle {
                            visible: pl.shared
                            anchors.right: parent.right; anchors.bottom: parent.bottom
                            anchors.rightMargin: -4; anchors.bottomMargin: -4
                            width: 22; height: 22; radius: 11
                            color: Theme.surfaceContainerHighest
                            DIcon { anchors.centerIn: parent; name: "public"; size: Ui.iconSizeSmall - 2; color: Theme.onSurfaceVariant }
                        }
                    }
                    Column {
                        anchors.left: icon.right
                        anchors.leftMargin: Ui.spacingL
                        anchors.right: plMore.left
                        anchors.rightMargin: Ui.spacingL
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; height: 24; text: pl.title; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                        StyledText { width: parent.width; height: 20; text: pl.subtitle; color: Theme.onSurfaceVariant }
                    }
                    DIconButton {
                        id: plMore
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "more_horiz"
                        tooltip: "More"
                        onClicked: {
                            Roon.openPlaylist(pl.oid);
                            root.itemMenu("playlist", pl.oid, plMore, { title: pl.title, subtitle: pl.subtitle })
                        }
                    }
                }
            }
        }
    }
    SelectionBar { parent: root.parent; sel: plSel; visible: plSel.active }
    DMenu {
        id: sortMenu
        items: [{ text: "Sort by", header: true }].concat(["name", "tracks", "length", "modified"].map(k => ({
            text: root.sortNames[k], action: k, checked: root.sort.key === k,
            trailingIcon: root.sort.key === k ? (root.sort.ascending ? "arrow_upward" : "arrow_downward") : ""
        })))
        onTriggered: key => Roon.sortPlaylists("page", key)
    }
    DMenu {
        id: newMenu
        items: [
            { text: "New playlist", icon: "playlist_add", action: "playlist" },
            { text: "New Smart Playlist", icon: "auto_awesome_motion", action: "smart" },
            { text: "New folder", icon: "create_new_folder", action: "folder" }
        ].filter(i => i.action !== "smart" || Roon.features.smartPlaylists)
        onTriggered: action => {
            if (action === "playlist") root.newPlaylist();
            else if (action === "smart") root.newSmartPlaylist();
            else if (action === "folder") root.newFolder(Roon.playlistFolderId);
        }
    }
    DMenu {
        id: folderMenu
        onTriggered: action => {
            if (action.startsWith("rename:")) {
                const rest = action.substring(7);
                const sep = rest.indexOf(":");
                root.renameFolder(rest.substring(0, sep), rest.substring(sep + 1));
            } else if (action.startsWith("delete:")) {
                deleteFolderDlg.begin(action.substring(7));
            } else if (action.startsWith("move:")) {
                moveFolderDlg.begin(action.substring(5));
            }
        }
    }
    function folderById(id) { return (Roon.playlistFolders || []).find(f => f.id === id) || ({ id: id, name: "" }); }
    // Roon's dialog_delete_folder: what the folder holds, the question, the warning, Delete / Cancel.
    DDialog {
        id: deleteFolderDlg
        property var folder: ({})
        function begin(id) { folder = root.folderById(id); open(); }
        readonly property int playlists: folder.count || 0
        readonly property int subfolders: (Roon.playlistFolders || []).filter(f => f.parentId === folder.id).length
        heading: "Delete folder"
        StyledText {
            visible: deleteFolderDlg.playlists + deleteFolderDlg.subfolders > 0
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: {
                const d = deleteFolderDlg;
                const parts = [];
                if (d.playlists > 0) parts.push(d.playlists === 1 ? "1 playlist" : d.playlists + " playlists");
                if (d.subfolders > 0) parts.push(d.subfolders === 1 ? "1 subfolder" : d.subfolders + " subfolders");
                return "This folder contains " + parts.join(" and ") + ".";
            }
        }
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Are you sure you want to delete the folder " + (deleteFolderDlg.folder.name || "") + "?" }
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; font.weight: Ui.fontWeightBold; text: "Playlists and subfolders will be permanently deleted." }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: deleteFolderDlg.close() },
            DButton { variant: "filled"; text: "Delete"; enabled: !!deleteFolderDlg.folder.custom; onClicked: { Roon.deletePlaylistFolder(deleteFolderDlg.folder.id); deleteFolderDlg.close(); } }
        ]
    }
    // Roon's dialog_move_folders: "Move folder", "New folder", the folders to pick from (Playlists = the root),
    // "Move here" (not into the folder itself), Cancel.
    DDialog {
        id: moveFolderDlg
        property var folder: ({})
        property string target: ""
        function begin(id) { folder = root.folderById(id); target = ""; open(); }
        heading: "Move folder"
        DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; iconName: "create_new_folder"; text: "New folder"; onClicked: { moveFolderDlg.close(); root.newFolder(moveFolderDlg.target); } }
        FolderTree {
            width: parent.width
            selected: moveFolderDlg.target
            excludeId: moveFolderDlg.folder.id || ""
            onPicked: id => moveFolderDlg.target = id
        }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: moveFolderDlg.close() },
            DButton {
                variant: "filled"; text: "Move here"
                enabled: moveFolderDlg.target !== moveFolderDlg.folder.id && moveFolderDlg.target !== (moveFolderDlg.folder.parentId || "")
                onClicked: { Roon.muse("playlistFolderMove", { folder: moveFolderDlg.folder.id, destination: moveFolderDlg.target }); moveFolderDlg.close(); }
            }
        ]
    }
    // Roon's dialog_delete_folder: the name, what it holds, and the bold warning.
    DDialog {
        id: delFolder
        property string fid
        readonly property var f: (Roon.playlistFolders || []).find(x => x.id === fid) || ({})
        readonly property int lists: f.count || 0
        readonly property int subs: (Roon.playlistFolders || []).filter(x => (x.parentId || "") === fid).length
        heading: "Delete folder"
        StyledText { width: parent.width; text: "Are you sure you want to delete the folder " + (delFolder.f.name || "") + "?"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: "This folder contains " + (delFolder.lists === 1 ? "1 playlist" : delFolder.lists + " playlists") + " and " + (delFolder.subs === 1 ? "1 subfolder" : delFolder.subs + " subfolders") + "." }
        StyledText { width: parent.width; text: "Playlists and subfolders will be permanently deleted."; font.weight: Ui.fontWeightBold; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: delFolder.close() },
            DButton { variant: "filled"; text: "Delete"; onClicked: { delFolder.close(); Roon.deletePlaylistFolder(delFolder.fid); } }
        ]
    }
}
