import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's playlist picker (add_menu.add_to_playlist): the playlists it can add to (not read-only,
// not smart) plus "New playlist" for things that are tracks underneath. `scope` is the queue's
// own picker (upcoming | previous | all).
SheetDialog {
    id: root
    property string kind: "track"
    property string oid: ""
    property string scope: ""
    property bool canCreate: true
    property var selArgs: null        // a selection ({oids} or {page, all, except}) instead of one oid
    readonly property var targets: {
        const out = [];
        const m = Roon.playlists;
        for (let i = 0; m && i < m.count; i++) {
            const p = m.get(i);
            if (p.editable !== false && !p.smart)
                out.push(p);
        }
        return out;
    }

    function openFor(kind, oid, args, canCreate, selection) {
        root.kind = kind || "track";
        root.oid = oid || "";
        root.selArgs = selection || null;
        root.scope = args && args.scope ? String(args.scope) : "";
        root.canCreate = canCreate !== false;
        newName.text = "";
        open();
    }
    function extra(base) {
        return root.scope !== "" ? Object.assign(base, { scope: root.scope }) : base;
    }
    function send(action, args) {
        if (root.selArgs)
            Roon.muse("itemAction", Object.assign({ kind: root.kind, action: action, args: args }, root.selArgs));
        else
            Roon.itemAction(root.kind, root.oid, action, args);
    }
    // checkPlaylistDuplicates' kind for the menu's kind (the objects' ids: tracks, albums and works are media).
    readonly property string dupKind: ({ track: "media", album: "media", work: "media", artist: "performers", performance: "performances", playlist: "playlists" })[root.kind] || ""
    // Roon asks Playlists::CheckDuplicate first (addmenu.broo:3816): with duplicates the dialog offers its add buttons, and
    // "Skip duplicates" / "Add only new tracks" add with excludeDuplicates.
    function pick(playlistOid) {
        close();
        const oids = root.selArgs ? (root.selArgs.oids || []) : (root.oid !== "" ? [root.oid] : []);
        if (root.dupKind === "" || root.scope !== "" || oids.length === 0 || !Router.window) {
            root.send("playlist", extra({ playlist: playlistOid }));
            return;
        }
        Router.window.checkPlaylistDuplicates(playlistOid, root.dupKind, oids, exclude => {
            root.send("playlist", extra(exclude ? { playlist: playlistOid, excludeDuplicates: true } : { playlist: playlistOid }));
        });
    }
    function create() {
        const name = newName.text.trim();
        if (name === "")
            return;
        close();
        // "New playlist" on the All tab makes it in the open folder (itemAction newPlaylist {folder}).
        const base = root.tab === "all" && root.folder !== "" ? { name: name, folder: root.folder } : { name: name };
        const oids = root.selArgs ? (root.selArgs.oids || []) : (root.oid !== "" ? [root.oid] : []);
        // Roon checks the selection against itself first (Skip duplicates: each track goes in once).
        if (root.dupKind === "" || root.scope !== "" || oids.length === 0 || !Router.window) {
            root.send("newPlaylist", extra(base));
            return;
        }
        Router.window.checkNewPlaylistDuplicates(name, root.dupKind, oids, exclude => {
            root.send("newPlaylist", extra(exclude ? Object.assign({ excludeDuplicates: true }, base) : base));
        });
    }


    // Roon's dialog_playlist_picker_v2: tabs "Recent" (by last change) and "All" (the folders, then the playlists, by name,
    // walking into folders), and the search icon's "Search" (a "Filter" box over every playlist). "New playlist" makes one.
    property string tab: "recent"           // recent | all | search
    property string folder: ""              // the All tab's open folder ("" = top)
    property string filterText: ""
    readonly property var folders: Roon.playlistFolders || []
    readonly property var folderPath: {
        const out = [];
        let id = folder;
        while (id !== "") {
            const f = folders.find(x => x.id === id);
            if (!f) break;
            out.unshift(f);
            id = f.parentId || "";
        }
        return out;
    }
    readonly property var rows: {
        if (tab === "recent")
            return targets.slice().sort((a, b) => Number(b.modified || 0) - Number(a.modified || 0)).slice(0, 25).map(p => ({ playlist: p }));
        if (tab === "search") {
            const f = filterText.toLowerCase();
            return targets.filter(p => f === "" || String(p.title || "").toLowerCase().indexOf(f) >= 0).map(p => ({ playlist: p }));
        }
        const fs = folders.filter(x => (x.parentId || "") === folder && !x.tidal).sort((a, b) => String(a.name).localeCompare(String(b.name)))
                          .map(x => ({ folderRow: x }));
        const ps = targets.filter(p => (p.folderId || "") === folder)
                          .sort((a, b) => String(a.sortKey || a.title).localeCompare(String(b.sortKey || b.title))).map(p => ({ playlist: p }));
        return fs.concat(ps);
    }
    onOpened: { tab = "recent"; folder = ""; filterText = ""; searchField.text = ""; }
    function shotTab(t) { tab = t || "all"; }
    // Screenshot / call-check hook: "New playlist" typed on the All tab inside folder f.
    function shotCreate(f, n) { tab = "all"; folder = f; newName.text = n; create(); }

    title: tab === "search" ? "Search" : "Add to playlist"
    preferredWidth: Kirigami.Units.gridUnit * 24
    preferredHeight: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.TabBar {
                Layout.fillWidth: true
                visible: root.tab !== "search"
                currentIndex: root.tab === "all" ? 1 : 0
                Controls.TabButton { text: "Recent"; onClicked: root.tab = "recent" }
                Controls.TabButton { text: "All"; onClicked: root.tab = "all" }
            }
            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                visible: root.tab === "search"
                placeholderText: "Filter"
                onTextChanged: root.filterText = text.trim()
            }
            Controls.ToolButton {
                icon.name: root.tab === "search" ? "go-previous" : "search"
                text: root.tab === "search" ? "Back" : "Search"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: { if (root.tab === "search") root.tab = "recent"; else { root.tab = "search"; searchField.forceActiveFocus(); } }
            }
        }
        // The All tab's folder trail: back up one level.
        Controls.ItemDelegate {
            Layout.fillWidth: true
            visible: root.tab === "all" && root.folder !== ""
            icon.name: "go-up"
            text: root.folderPath.map(f => f.name).join(" › ")
            onClicked: root.folder = root.folderPath.length > 1 ? root.folderPath[root.folderPath.length - 2].id : ""
        }
        RowLayout {
            visible: root.canCreate
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.TextField {
                id: newName
                Layout.fillWidth: true
                placeholderText: "New playlist"
                onAccepted: root.create()
            }
            Controls.Button {
                text: "New playlist"
                icon.name: "list-add"
                enabled: newName.text.trim() !== ""
                onClicked: root.create()
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Repeater {
            model: root.rows
            delegate: Controls.ItemDelegate {
                id: pl
                required property var modelData
                readonly property var p: modelData.playlist || null
                readonly property var f: modelData.folderRow || null
                Layout.fillWidth: true
                onClicked: { if (f) root.folder = f.id; else root.pick(p.oid); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        visible: !!pl.f
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                        source: "folder"
                    }
                    CoverImage {
                        visible: !!pl.p
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                        imageKey: pl.p ? pl.p.image || "" : ""
                        requestSize: 96
                        fallbackIcon: "view-media-playlist"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: pl.f ? pl.f.name || "" : pl.p.title || ""; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: pl.p ? pl.p.subtitle || "" : ""
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                            elide: Text.ElideRight
                        }
                    }
                    Kirigami.Icon {
                        visible: !!pl.f
                        source: "arrow-right"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                }
            }
        }
        Controls.Label {
            visible: root.rows.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: root.tab === "search" ? "No playlists match." : root.canCreate ? "No playlists here yet. Name a new one above." : "No playlists here yet."
        }
    }
}
