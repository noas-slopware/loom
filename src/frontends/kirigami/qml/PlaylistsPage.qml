import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// My Playlists (Roon's playlist browser): breadcrumbs when inside a folder, the sort menu ("By date
// modified", with its direction), Filter, + New (Playlist / Smart Playlist / Folder), the folder
// tiles of the level you are at (the TIDAL group tile and your own folders), then the playlists
// with "181 tracks, 12 hours" and their ⋮ menus.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    title: currentFolder() ? currentFolder().name : "My Playlists"

    readonly property var sort: Roon.playlistsSort || ({ key: "modified", ascending: false })
    readonly property var sortNames: ({ name: "Name", tracks: "Track count", length: "Length", modified: "Date modified" })
    readonly property bool filtering: Roon.playlistsFilter !== ""
    readonly property bool compact: root.compact
    // Re-read when folders or the folder id change (they are plain lists on the controller).
    readonly property var folders: { Roon.playlistFolders; return Roon.playlistFolders || []; }
    readonly property string folderId: Roon.playlistFolderId

    Component.onDestruction: {
        Roon.playlistsFilter = "";
        Roon.playlistFolderId = "";
    }

    function folderById(id) {
        for (let i = 0; i < folders.length; i++)
            if (folders[i].id === id)
                return folders[i];
        return null;
    }
    function currentFolder() { return folderId ? folderById(folderId) : null; }
    // My Playlists › parent › ... › this folder, as [{id, name}] (the root is implied).
    function crumbs() {
        const out = [];
        let f = currentFolder();
        for (let guard = 0; f && guard < 12; guard++) {
            out.unshift(f);
            f = f.parentId ? folderById(f.parentId) : null;
        }
        return out;
    }
    // The folders of this level only (a search looks through everything).
    function visibleFolders() {
        if (filtering)
            return [];
        const out = [];
        for (let i = 0; i < folders.length; i++)
            if ((folders[i].parentId || "") === folderId)
                out.push(folders[i]);
        return out;
    }
    function playlistCountText(n) { return Ui.plural(n, "playlist"); }
    readonly property int folderCount: visibleFolders().length
    readonly property string subtitle: {
        const n = Roon.playlists.count;
        if (folderId !== "")
            return playlistCountText(n);
        const p = playlistCountText(Roon.playlistCount);
        return folderCount > 0 ? p + " · " + Ui.plural(folderCount, "folder") : p;
    }
    function focusFilter() { if (list.headerItem) list.headerItem.focusFilter(); }

    // Screenshot hooks (Main: "<page>@<function>"): they only open things.
    function openSortMenu() { if (list.headerItem) list.headerItem.openSort(); }
    function openNewMenu() { if (list.headerItem) list.headerItem.openNew(); }
    function openEditFirst() { if (Roon.playlists.count) root.openEditPlaylist(Roon.playlists.get(0).oid); }
    function openMoveFirst() { if (Roon.playlists.count) root.openMovePlaylist(Roon.playlists.get(0).oid); }
    function openCreateDialog() { root.openCreatePlaylist(); }
    function openSmartDialog() { root.openCreateSmartPlaylist(); }
    function openFolderDialog() { root.openCreateFolder(""); }
    function openFirst() { if (Roon.playlists.count) Router.window.openPlaylist(Roon.playlists.get(0).oid); }
    function openFolderFirst() {
        const f = folders.find(x => !!x.custom);
        if (f)
            Roon.playlistFolderId = f.id;
    }
    function filterNoMatch() { Roon.playlistsFilter = "zzzz"; }
    function openFolderMenu() { if (list.headerItem) list.headerItem.openFolderMenu(); }
    function openDeleteFolder() { const f = folders.find(x => !!x.custom); if (f) { deleteFolder.folderId = f.id; deleteFolder.name = f.name || ""; deleteFolder.open(); } }
    function openRowMenu() { if (Roon.playlists.count) Router.window.openContextMenu("playlist", Roon.playlists.get(0).oid, { title: Roon.playlists.get(0).title }); }

    // Roon's selection bar: Select (or Ctrl+click) ticks playlists; the bar has Play, ⋯ and Delete (when every one can be deleted).
    SelectionState {
        id: selState
        provider: function () { const out = []; for (let i = 0; i < Roon.playlists.count; i++) out.push({ oid: Roon.playlists.get(i).oid, i: i }); return out; }
    }
    property var headerBar: null
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) selState.toggle(Roon.playlists.get(i).oid, i); }
    function shotMenu() { shotBar(2); Qt.callLater(() => page.headerBar.openMenu(null)); }
    function shotDelete() { shotBar(2); page.headerBar.shotAsk("delete"); }
    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            id: playlistsBar
            sel: selState
            surface: "playlists"
            kind: "playlist"
            menuContext: "grid"
            Component.onCompleted: page.headerBar = playlistsBar
        }
    }

    Shortcut {
        sequence: "/"
        enabled: page.isCurrentPage
        onActivated: page.focusFilter()
    }

    // Roon's dialog_delete_folder: the question, how many playlists and subfolders the folder holds, and the warning in bold.
    SheetDialog {
        id: deleteFolder
        property string folderId
        property string name
        readonly property int playlistCount: { const f = page.folders.find(x => x.id === folderId); return f ? (f.count || 0) : 0; }
        readonly property int subfolderCount: page.folders.filter(x => x.parentId === folderId).length
        title: "Delete folder"
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: deleteFolder.close() },
            Kirigami.Action {
                text: "Delete"
                icon.name: "edit-delete"
                onTriggered: { Roon.deletePlaylistFolder(deleteFolder.folderId); deleteFolder.close(); }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 22; wrapMode: Text.Wrap; text: "Are you sure you want to delete the folder \"" + deleteFolder.name + "\"?" }
            Controls.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 22
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: "This folder contains " + Ui.plural(deleteFolder.playlistCount, "playlist") + " and " + Ui.plural(deleteFolder.subfolderCount, "subfolder") + "."
            }
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 22; wrapMode: Text.Wrap; font.weight: Font.Bold; text: "Playlists and subfolders will be permanently deleted." }
        }
    }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: Roon.playlists

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.largeSpacing
            function focusFilter() { filterField.forceActiveFocus(); }
            function openSort() { sortMenu.popup(sortButton, 0, sortButton.height); }
            function openNew() { newMenu.popup(newButton, newButton.width - newMenu.width, newButton.height); }
            function openFolderMenu() {
                for (let i = 0; i < folderRepeater.count; i++) {
                    const it = folderRepeater.itemAt(i);
                    if (it && it.hasMenu) { it.openMenu(); return; }
                }
            }

            // My Playlists › folder › subfolder
            Flow {
                visible: page.folderId !== ""
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing
                LinkText {
                    text: "My Playlists"
                    href: "x"
                    routed: false
                    baseColor: Kirigami.Theme.disabledTextColor
                    onActivated: Roon.playlistFolderId = ""
                }
                Repeater {
                    model: page.crumbs()
                    delegate: Row {
                        id: crumb
                        required property var modelData
                        required property int index
                        readonly property bool current: index === page.crumbs().length - 1
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            width: Kirigami.Units.iconSizes.small
                            height: width
                            source: "go-next"
                            isMask: true
                            color: Kirigami.Theme.disabledTextColor
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        LinkText {
                            text: crumb.modelData.name
                            href: crumb.current ? "" : "x"
                            routed: false
                            baseColor: crumb.current ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                            onActivated: Roon.playlistFolderId = crumb.modelData.id
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: page.folderId === "" ? Kirigami.Units.largeSpacing : 0
                Controls.Label {
                    Layout.fillWidth: true
                    text: page.subtitle
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.ToolButton {
                    visible: Roon.playlists.count > 0
                    icon.name: "edit-select-all"
                    text: "Select"
                    display: page.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                    onClicked: selState.active = true
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: "Select playlists (or Ctrl+click)"
                }
            }

            // Sort, Filter and New in one row; on a phone Sort and New, with Filter under them.
            GridLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                columns: page.compact ? 3 : 4
                columnSpacing: Kirigami.Units.smallSpacing
                rowSpacing: Kirigami.Units.smallSpacing
                Controls.ToolButton {
                    id: sortButton
                    Layout.row: 0
                    Layout.column: 0
                    text: "By " + (page.sortNames[page.sort.key] || "date modified").toLowerCase()
                    icon.name: page.sort.ascending ? "view-sort-ascending" : "view-sort-descending"
                    display: Controls.AbstractButton.TextBesideIcon
                    down: sortMenu.visible
                    Accessible.role: Accessible.ButtonMenu
                    onClicked: sortMenu.popup(sortButton, 0, sortButton.height)
                    SheetMenu {
                        id: sortMenu
                        Controls.MenuItem { text: "Sort by"; enabled: false }
                        Controls.MenuSeparator {}
                        Repeater {
                            model: ["name", "tracks", "length", "modified"]
                            delegate: Controls.MenuItem {
                                required property string modelData
                                readonly property bool current: page.sort.key === modelData
                                text: page.sortNames[modelData]
                                checkable: true
                                checked: current
                                icon.name: current ? (page.sort.ascending ? "view-sort-ascending" : "view-sort-descending") : ""
                                onTriggered: Roon.sortPlaylists("page", modelData)
                            }
                        }
                    }
                }
                Item { Layout.row: 0; Layout.column: 1; Layout.fillWidth: true }
                Kirigami.SearchField {
                    id: filterField
                    Layout.row: page.compact ? 1 : 0
                    Layout.column: page.compact ? 0 : 2
                    Layout.columnSpan: page.compact ? 3 : 1
                    Layout.fillWidth: page.compact
                    Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 14
                    placeholderText: "Filter"
                    text: Roon.playlistsFilter
                    onTextChanged: if (text !== Roon.playlistsFilter) Roon.playlistsFilter = text
                    Keys.onEscapePressed: text = ""
                }
                Controls.Button {
                    id: newButton
                    Layout.row: 0
                    Layout.column: page.compact ? 2 : 3
                    Layout.alignment: Qt.AlignRight
                    text: "New"
                    icon.name: "list-add"
                    down: newMenu.visible
                    Accessible.role: Accessible.ButtonMenu
                    onClicked: newMenu.popup(newButton, newButton.width - newMenu.width, newButton.height)
                    SheetMenu {
                        id: newMenu
                        Controls.MenuItem { text: "New playlist"; icon.name: "view-media-playlist"; onTriggered: root.openCreatePlaylist() }
                        Controls.MenuItem { text: "New Smart Playlist"; icon.name: "tools-wizard"; onTriggered: root.openCreateSmartPlaylist() }
                        Controls.MenuItem { text: "New folder"; icon.name: "folder-new"; onTriggered: root.openCreateFolder(Roon.playlistFolderId) }
                    }
                }
            }

            // Folder tiles: the TIDAL group tile and your own folders.
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Repeater {
                    id: folderRepeater
                    model: page.visibleFolders()
                    delegate: Controls.ItemDelegate {
                        id: frow
                        required property var modelData
                        readonly property bool hasMenu: !!modelData.custom
                        function openMenu() { folderMenu.popup(folderMore, folderMore.width - folderMenu.width, folderMore.height); }
                        Layout.fillWidth: true
                        onClicked: Roon.playlistFolderId = modelData.id
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Rectangle {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                                Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                                radius: Kirigami.Units.cornerRadius
                                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08)
                                ServiceMark { anchors.centerIn: parent; visible: !!frow.modelData.tidal; size: Kirigami.Units.gridUnit * 1.4 }
                                Kirigami.Icon {
                                    anchors.centerIn: parent
                                    visible: !frow.modelData.tidal
                                    width: Kirigami.Units.iconSizes.medium
                                    height: width
                                    source: "folder"
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: frow.modelData.name || ""
                                    elide: Text.ElideRight
                                    font.weight: Font.DemiBold
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: page.playlistCountText(frow.modelData.count || 0)
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                            Controls.ToolButton {
                                id: folderMore
                                visible: !!frow.modelData.custom
                                icon.name: "overflow-menu"
                                text: "More"
                                display: Controls.AbstractButton.IconOnly
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: text
                                onClicked: folderMenu.popup(folderMore, folderMore.width - folderMenu.width, folderMore.height)
                                SheetMenu {
                                    id: folderMenu
                                    Controls.MenuItem {
                                        text: "Rename folder…"
                                        icon.name: "edit-rename"
                                        onTriggered: root.openRenameFolder(frow.modelData.id, frow.modelData.name)
                                    }
                                    Controls.MenuItem {
                                        text: "Delete folder"
                                        icon.name: "edit-delete"
                                        onTriggered: {
                                            deleteFolder.folderId = frow.modelData.id;
                                            deleteFolder.name = frow.modelData.name || "";
                                            deleteFolder.open();
                                        }
                                    }
                                }
                            }
                            Kirigami.Icon {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                                source: "go-next"
                                isMask: true
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }
                    }
                }
            }

            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: Roon.playlists.count === 0 && page.folderCount === 0
                iconName: page.filtering ? "edit-find" : "view-media-playlist"
                text: page.filtering ? "No playlists or folders match \"" + Roon.playlistsFilter + "\""
                    : page.folderId !== "" ? "No playlists in this folder yet."
                    : "Your playlists will go here. Create one to get started!"
            }
        }

        delegate: Controls.ItemDelegate {
            id: pRow
            required property int index
            required property var model
            width: list.width
            highlighted: selState.active && selState.isPicked(model.oid)
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if (selState.active) selState.toggle(model.oid, index);
                else Router.window.openPlaylist(model.oid);
            }
            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; selState.toggle(pRow.model.oid, pRow.index); }
            }
            ContextTrigger {
                id: hold
                menuKind: "playlist"
                menuOid: pRow.model.oid || ""
                menuHint: ({ title: pRow.model.title || "", subtitle: pRow.model.subtitle || "", image: pRow.model.image || "" })
                onRequested: Roon.openPlaylist(pRow.model.oid)
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.CheckBox {
                    visible: selState.active
                    checked: selState.isPicked(pRow.model.oid)
                    focusPolicy: Qt.NoFocus
                    onClicked: selState.toggle(pRow.model.oid, pRow.index)
                }
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                    Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                    imageKey: pRow.model.image || ""
                    requestSize: 160
                    fallbackIcon: pRow.model.smart ? "tools-wizard" : "view-media-playlist"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: pRow.model.title || ""
                        elide: Text.ElideRight
                        font.weight: Font.DemiBold
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: pRow.model.subtitle || ""
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.ToolButton {
                    icon.name: "media-playback-start"
                    text: "Play now"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    onClicked: Roon.playPlaylist("now", "", pRow.model.oid)
                }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    onClicked: {
                        Roon.openPlaylist(pRow.model.oid);
                        Router.window.openContextMenu("playlist", pRow.model.oid || "", { title: pRow.model.title || "", subtitle: pRow.model.subtitle || "", image: pRow.model.image || "" });
                    }
                }
            }
        }
    }
}
