import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's playlist picker (add_menu.add_to_playlist): the playlists it can add to (not read-only,
// not smart) plus "New playlist" for things that are tracks underneath. M3 basic dialog.
Popup {
    id: root
    focus: true
    property string kind
    property string oid
    property var args: ({})
    property bool canCreate: true
    // A selection (the bar's ⋯ > Add to playlist): every item goes in with one call.
    property var oids: []
    readonly property var targets: {
        const out = [];
        for (let i = 0; i < Roon.playlists.count; i++) {
            const p = Roon.playlists.get(i);
            if (p.editable !== false && !p.smart)
                out.push(p);
        }
        return out;
    }
    property string tab: "recent"
    property string folder: ""
    property string filter: ""
    readonly property var shown: tab === "recent" ? targets.slice().sort((a, b) => (b.modified || 0) - (a.modified || 0)).slice(0, 12)
                               : tab === "all" ? targets.filter(p => (p.folderId || "") === folder).sort((a, b) => String(a.title).localeCompare(String(b.title)))
                               : targets.filter(p => filter === "" || String(p.title).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
    onAboutToShow: { tab = "recent"; folder = ""; filter = ""; overlayHost = Overlay.overlay; }
    function openForMany(kind, oids) {
        root.kind = kind;
        root.oid = "";
        root.oids = oids;
        root.args = ({});
        root.canCreate = true;
        newName.text = "";
        open();
    }
    function openFor(kind, oid, args, canCreate) {
        root.oids = [];
        root.kind = kind;
        root.oid = oid;
        root.args = args || {};
        root.canCreate = canCreate;
        newName.text = "";
        open();
    }
    // Roon checks for duplicates first (Playlists::CheckDuplicate): with some, its warning asks before adding.
    property string pendingPlaylist: ""
    // The window's overlay, kept while the picker is open (the warning opens after it closed).
    property Item overlayHost: null
    function pick(playlistOid) {
        close();
        pendingPlaylist = playlistOid;
        const kinds = { track: "media", album: "media", artist: "performers", composer: "composers", work: "performances", playlist: "playlists" };
        const k = kinds[root.kind];
        if (!k) { add(playlistOid); return; }
        Roon.muse("checkPlaylistDuplicates", { playlist: playlistOid, kind: k, oids: root.oids.length ? root.oids : [root.oid] });
        dupTimer.restart();
    }
    // New playlist runs the same check first (G_check_playlist_duplicates with no target playlist: the Core checks the
    // selection against itself); `newName` waits for the answer, then Create goes on, or the warning asks.
    property string pendingNew: ""
    function checkNew(name) {
        const kinds = { track: "media", album: "media", artist: "performers", composer: "composers", work: "performances", playlist: "playlists" };
        const k = kinds[root.kind];
        if (!k) { createNew(name, false); return; }
        pendingNew = name;
        Roon.muse("checkPlaylistDuplicates", { newPlaylist: true, name: name, kind: k, oids: root.oids.length ? root.oids : [root.oid] });
        dupTimer.restart();
    }
    function createNew(name, skip) {
        const extra = skip ? { excludeDuplicates: true } : ({});
        if (root.oids.length > 0) { Roon.muse("itemAction", { kind: root.kind, oids: root.oids, action: "newPlaylist", args: Object.assign({ name: name }, extra) }); return; }
        Roon.itemAction(root.kind, root.oid, "newPlaylist", Object.assign({ name: name }, root.args, extra));
    }
    Timer { id: dupTimer; interval: 2500; onTriggered: {
        if (root.pendingNew !== "") { const n = root.pendingNew; root.pendingNew = ""; root.createNew(n, false); }
        else if (root.pendingPlaylist !== "") { const p = root.pendingPlaylist; root.pendingPlaylist = ""; root.add(p); }
    } }
    Connections {
        target: Roon
        function onPlaylistDuplicatesChanged() {
            const d = Roon.playlistDuplicates;
            if (root.pendingNew !== "") {
                if (String(d.playlist || "") !== "" || String(d.name || "") !== root.pendingNew || !d.status) return;
                dupTimer.stop();
                if ((d.duplicates || 0) > 0) dupDialog.open();
                else { const n = root.pendingNew; root.pendingNew = ""; root.createNew(n, false); }
                return;
            }
            if (root.pendingPlaylist === "" || String(d.playlist || "") !== root.pendingPlaylist || !d.status) return;
            dupTimer.stop();
            if ((d.duplicates || 0) > 0) dupDialog.open();
            else { const p = root.pendingPlaylist; root.pendingPlaylist = ""; root.add(p); }
        }
    }
    // dialog_playlist_duplicate_warning.
    DDialog {
        id: dupDialog
        // Opened after the picker closed: parented to the window's overlay through the picker's own parent.
        parent: root.overlayHost
        anchors.centerIn: parent
        readonly property var d: Roon.playlistDuplicates
        heading: d.title || "Duplicate tracks found"
        dialogWidth: 420
        StyledText { width: parent.width; text: dupDialog.d.text || ""; wrapMode: Text.WordWrap }
        StyledText { width: parent.width; visible: !!dupDialog.d.detail; text: dupDialog.d.detail || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        onClosed: { Roon.muse("clearPlaylistDuplicates"); root.pendingPlaylist = ""; root.pendingNew = ""; }
        // Roon's buttons for the case (addmenu.broo:3816-3819), as loomd sends them: [{label, action: add | addNew | cancel}].
        // `addNew` ("Skip duplicates" / "Add only new tracks") adds with exclude_duplicates.
        buttons: [
            Repeater {
                model: dupDialog.d.buttons || []
                delegate: DButton {
                    required property var modelData
                    variant: modelData.action === "add" || modelData.action === "addNew" ? "filled" : "text"
                    text: modelData.label
                    onClicked: {
                        const p = root.pendingPlaylist;
                        const n = root.pendingNew;
                        dupDialog.close();
                        if (n !== "") { if (modelData.action === "add") root.createNew(n, false); else if (modelData.action === "addNew") root.createNew(n, true); }
                        else if (modelData.action === "add") root.add(p);
                        else if (modelData.action === "addNew") root.add(p, true);
                    }
                }
            }
        ]
    }
    function add(playlistOid, excludeDuplicates) {
        const skip = excludeDuplicates === true ? { excludeDuplicates: true } : ({});
        if (root.oids.length > 0) { Roon.muse("itemAction", { kind: root.kind, oids: root.oids, action: "playlist", args: Object.assign({ playlist: playlistOid }, skip) }); return; }
        Roon.itemAction(root.kind, root.oid, "playlist", Object.assign({ playlist: playlistOid }, root.args, skip));
    }
    // Screenshot / call-check hook: Create with this name typed.
    function shotCreate(name) { newName.text = name; create(); }
    function create() {
        const name = newName.text.trim();
        if (name === "")
            return;
        close();
        root.checkNew(name);
    }

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(440, parent ? parent.width - 48 : 440)
    height: Math.min(implicitHeight, parent ? parent.height - 48 : 600)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { text: "Add to playlist"; font.pixelSize: Ui.fontSizeXXLarge }
        // Roon's v2 picker: "Recent", "All" (folders, then playlists by name) and "Search".
        Row {
            spacing: Ui.spacingS
            Repeater { model: [{ id: "recent", t: "Recent" }, { id: "all", t: "All" }, { id: "search", t: "Search" }]; delegate: DChip { required property var modelData; text: modelData.t; selected: root.tab === modelData.id; onClicked: { root.tab = modelData.id; root.folder = ""; } } }
        }
        DTextField { visible: root.tab === "search"; width: parent.width; placeholder: "Filter"; onEdited: root.filter = text.trim() }
        Row {
            visible: root.tab === "all" && root.folder !== ""
            spacing: Ui.spacingS
            DIconButton { icon: "arrow_back"; tooltip: "Back"; buttonSize: 32; onClicked: root.folder = ((Roon.playlistFolders || []).find(f => f.id === root.folder) || {}).parentId || "" }
            StyledText { anchors.verticalCenter: parent.verticalCenter; text: ((Roon.playlistFolders || []).find(f => f.id === root.folder) || {}).name || ""; font.weight: Ui.fontWeightMedium }
        }
        Column {
            visible: root.tab === "all"
            width: parent.width
            spacing: 2
            Repeater {
                model: root.tab === "all" ? (Roon.playlistFolders || []).filter(f => (f.parentId || "") === root.folder && !f.tidal).sort((a, b) => String(a.name).localeCompare(String(b.name))) : []
                delegate: ListRow { required property var modelData; width: parent.width; height: 48; onClicked: root.folder = modelData.id
                    DIcon { id: fic; anchors.verticalCenter: parent.verticalCenter; name: "folder"; color: Theme.primary }
                    StyledText { anchors.left: fic.right; anchors.leftMargin: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData.name } }
            }
        }
        // New playlist: name it, Enter or Create makes it with this item in it.
        Rectangle {
            visible: root.canCreate
            width: parent.width
            height: 48
            radius: Theme.radius("xs")
            color: Theme.surfaceContainerHighest
            border.width: newName.activeFocus ? 2 : 0
            border.color: Theme.primary
            TextInput {
                id: newName
                anchors.left: parent.left
                anchors.right: createButton.left
                anchors.leftMargin: Ui.spacingL
                anchors.rightMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                font.family: Theme.fontFamily
                font.pixelSize: Ui.fontSizeLarge
                color: Theme.onSurface
                clip: true
                selectByMouse: true
                selectionColor: Theme.withAlpha(Theme.primary, 0.3)
                selectedTextColor: Theme.onSurface
                onAccepted: root.create()
                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !newName.text && !newName.activeFocus
                    text: "New playlist"
                    font.pixelSize: Ui.fontSizeLarge
                    color: Theme.onSurfaceVariant
                }
            }
            DButton {
                id: createButton
                anchors.right: parent.right
                anchors.rightMargin: Ui.spacingXS
                anchors.verticalCenter: parent.verticalCenter
                variant: "filled"
                text: "Create"
                buttonHeight: Ui.buttonHeightXS
                enabled: newName.text.trim() !== ""
                onClicked: root.create()
            }
        }
        ListView {
            id: list
            width: parent.width
            height: Math.min(contentHeight, 360)
            clip: true
            spacing: 2
            model: root.shown
            boundsBehavior: Flickable.StopAtBounds
            SmoothWheel {}
            delegate: ListRow {
                id: pl
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 64
                first: index === 0
                last: index === ListView.view.count - 1
                onClicked: root.pick(modelData.oid)
                CoverArt {
                    id: plCover
                    anchors.verticalCenter: parent.verticalCenter
                    width: 44; height: 44
                    imageKey: pl.modelData.image || ""
                    radius: Theme.radius("s")
                    requestSize: 96
                    placeholderIcon: "queue_music"
                }
                Column {
                    anchors.left: plCover.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: pl.modelData.title; font.weight: Ui.fontWeightMedium }
                    StyledText { width: parent.width; text: pl.modelData.subtitle || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
            }
        }
        StyledText {
            visible: root.targets.length === 0
            width: parent.width
            wrapMode: Text.WordWrap
            text: root.canCreate ? "No playlists here yet. Name a new one above." : "No playlists here yet."
            color: Theme.onSurfaceVariant
        }
        Item {
            width: parent.width
            height: Ui.buttonHeightS
            DButton { anchors.right: parent.right; variant: "text"; text: "Cancel"; onClicked: root.close() }
        }
    }
}
