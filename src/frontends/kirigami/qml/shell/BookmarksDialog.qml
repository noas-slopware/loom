import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's bookmarks (topbar.broo:1103-1385): "Add bookmark" (name it; Ctrl+B), "Manage bookmarks" (dialog_manage_bookmarks:
// a checkbox per row, "Rename", a drag handle to reorder, Ctrl+A / Ctrl+D, a delete bar for the ticked ones, "You don't
// have any bookmarks") and the rename dialog (dialog_rename_bookmark: "Save" / "Cancel", "Enter a name for your bookmark").
// With a Core that stores bookmarks (core) everything goes to loomd: bookmarkAddPage / bookmarkAdd, bookmarkRename,
// bookmarkDelete, bookmarkMove. Without one the list is Loom's own ({name, page, args}) and changes go out as signals.
SheetDialog {
    id: root
    property string mode: "add"          // add | manage
    property bool core: false
    property var bookmarks: []
    property string suggestedName: ""
    property string targetPage: "home"
    property var targetArgs: ({})
    property var ticked: ({})
    property string error: ""
    signal added(string name)
    signal changed(var list)

    title: mode === "add" ? "Add bookmark" : "Bookmarks"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: mode === "add" ? [cancelAction, saveAction] : [deleteAction, doneAction]
    readonly property Kirigami.Action cancelAction: Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    readonly property Kirigami.Action saveAction: Kirigami.Action {
        text: "Save"
        icon.name: "bookmark-new"
        onTriggered: root.add(nameField.text.trim())
    }
    readonly property int tickedCount: Object.keys(ticked).length
    // The delete bar (manage_bookmarks.delete_bar): shown with a selection.
    readonly property Kirigami.Action deleteAction: Kirigami.Action {
        text: root.tickedCount === 1 ? "Delete 1 bookmark" : "Delete " + root.tickedCount + " bookmarks"
        icon.name: "edit-delete"
        visible: root.tickedCount > 0
        onTriggered: root.deleteTicked()
    }
    readonly property Kirigami.Action doneAction: Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    onAboutToShow: { nameField.text = suggestedName; error = ""; ticked = ({}); dragging = false; syncRows(); }
    onOpened: if (mode === "add") { nameField.forceActiveFocus(); nameField.selectAll(); }

    function idOf(b, i) { return b.id !== undefined ? String(b.id) : "local:" + i; }

    // Loom page -> loomd's bookmarkAddPage page (Roon's own types): Roon's restore opens these too.
    function add(name) {
        if (name === "") {
            error = "Enter a name for your bookmark";
            return;
        }
        if (!core) {
            added(name);
            close();
            return;
        }
        const a = targetArgs || {};
        const plain = { home: "home", discover: "explore", nowplaying: "nowPlaying", albums: "albums", artists: "artists",
                        composers: "composers", compositions: "works", tracks: "tracks", tags: "tags", history: "history",
                        liveradio: "radio", myliveradio: "radioLibrary", folders: "folders", genres: "genres", playlists: "playlists" };
        let req = null;
        if (plain[targetPage])
            req = { name: name, page: plain[targetPage] };
        else if (targetPage.indexOf("service:") === 0)
            req = { name: name, page: targetPage.substring(8) };
        else if (targetPage === "search")
            req = { name: name, page: "search", terms: a.terms || "" };
        else if (targetPage === "genre")
            req = { name: name, page: "genre", genre: a.name || "" };
        else if (targetPage === "album" && Roon.album && Roon.album.oid)
            req = { name: name, page: "album", oid: String(Roon.album.oid) };
        else if (targetPage === "artist" && ((Roon.artist && Roon.artist.oid) || a.oid))
            req = { name: name, page: "artist", oid: String((Roon.artist && Roon.artist.oid) || a.oid) };
        else if (targetPage === "work" && Roon.work && Roon.work.oid)
            req = { name: name, page: "work", oid: String(Roon.work.oid) };
        else if (targetPage === "playlist" && a.oid)
            req = { name: name, page: "playlist", oid: String(a.oid) };
        else if (targetPage === "tag" && a.id)
            req = { name: name, page: "tag", oid: String(a.id) };
        if (req)
            Roon.muse("bookmarkAddPage", req);
        else   // a Loom-only page: a type Roon's restore ignores, Loom reopens it from its args.
            Roon.muse("bookmarkAdd", { name: name, type: "loom:" + targetPage, data: a });
        close();
    }
    // Reordering: the drag handle moves the row in `rows` while the finger moves (Kirigami's ListItemDragHandle wants a
    // model that moves live, and a delegate whose dragged item is a child of it); the drop sends the new order once.
    // `src` is the row's place in `bookmarks`, so the order maps back to the bookmarks themselves.
    property bool dragging: false
    ListModel { id: rows }
    function syncRows() {
        if (dragging)
            return;   // after the drop
        const same = rows.count === bookmarks.length && bookmarks.every((b, i) => rows.get(i).rid === idOf(b, i) && rows.get(i).name === (b.name || ""));
        if (same) {
            for (let i = 0; i < rows.count; i++)
                rows.setProperty(i, "src", i);
            return;
        }
        rows.clear();
        bookmarks.forEach((b, i) => rows.append({ rid: idOf(b, i), name: b.name || "", src: i }));
    }
    onBookmarksChanged: syncRows()
    function commitOrder() {
        dragging = false;
        const l = [];
        for (let i = 0; i < rows.count; i++)
            l.push(bookmarks[rows.get(i).src]);
        if (l.length !== bookmarks.length || l.every((b, i) => b === bookmarks[i])) {
            syncRows();
            return;
        }
        if (core)
            Roon.muse("bookmarkMove", { ids: l.map(x => String(x.id)) });
        else
            changed(l);
    }
    function deleteTicked() {
        const ids = Object.keys(ticked);
        if (core) {
            Roon.muse("bookmarkDelete", { ids: ids });
        } else {
            changed(bookmarks.filter((b, i) => !ticked[idOf(b, i)]));
        }
        ticked = ({});
    }
    function rename(i, name) {
        if (core) {
            Roon.muse("bookmarkRename", { id: String(bookmarks[i].id), name: name });
        } else {
            const l = bookmarks.slice();
            l[i] = Object.assign({}, l[i], { name: name });
            changed(l);
        }
    }
    function selectAll() { const t = {}; bookmarks.forEach((b, i) => t[idOf(b, i)] = true); ticked = t; }

    Shortcut { sequence: "Ctrl+A"; enabled: root.opened && root.mode === "manage"; onActivated: root.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.opened && root.mode === "manage"; onActivated: root.ticked = ({}) }

    ColumnLayout {
        spacing: 0
        Controls.TextField {
            id: nameField
            visible: root.mode === "add"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            placeholderText: "Bookmark name"
            onTextChanged: root.error = ""
            onAccepted: root.saveAction.trigger()
        }
        Kirigami.InlineMessage {
            visible: root.mode === "add" && root.error !== ""
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            type: Kirigami.MessageType.Error
            text: root.error
        }
        Kirigami.PlaceholderMessage {
            visible: root.mode === "manage" && root.bookmarks.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.gridUnit
            icon.name: "bookmarks"
            text: "You don't have any bookmarks"
        }
        ListView {
            id: list
            visible: root.mode === "manage" && root.bookmarks.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 22)
            clip: true
            model: root.mode === "manage" ? rows : null
            reuseItems: false
            moveDisplaced: Transition { YAnimator { duration: Kirigami.Units.longDuration; easing.type: Easing.InOutQuad } }
            delegate: Item {
                id: slot
                required property string rid
                required property string name
                required property int src
                required property int index
                width: ListView.view.width
                implicitHeight: row.implicitHeight
                Controls.ItemDelegate {
                    id: row
                    width: slot.width
                    onClicked: { const t = Object.assign({}, root.ticked); if (t[slot.rid]) delete t[slot.rid]; else t[slot.rid] = true; root.ticked = t; }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.ListItemDragHandle {
                            listItem: row
                            listView: list
                            onDragActiveChanged: if (dragActive) root.dragging = true
                            onMoveRequested: (oldIndex, newIndex) => rows.move(oldIndex, newIndex, 1)
                            onDropped: root.commitOrder()
                        }
                        Controls.CheckBox {
                            checked: !!root.ticked[slot.rid]
                            onToggled: row.clicked()
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: slot.name
                            elide: Text.ElideRight
                        }
                        Kirigami.LinkButton {
                            text: "Rename"
                            onClicked: { renameDialog.index = slot.src; renameDialog.open(); }
                        }
                    }
                }
            }
        }
    }

    SheetDialog {
        id: renameDialog
        property int index: -1
        parent: Controls.Overlay.overlay
        title: "Rename"
        preferredWidth: Kirigami.Units.gridUnit * 22
        standardButtons: Kirigami.Dialog.NoButton
        property string error: ""
        footerActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: renameDialog.close() },
            Kirigami.Action {
                text: "Save"
                icon.name: "document-save"
                onTriggered: {
                    const n = renameField.text.trim();
                    if (n === "") {
                        renameDialog.error = "Enter a name for your bookmark";
                        return;
                    }
                    root.rename(renameDialog.index, n);
                    renameDialog.close();
                }
            }
        ]
        onAboutToShow: { error = ""; renameField.text = index >= 0 && root.bookmarks[index] ? root.bookmarks[index].name : ""; }
        onOpened: { renameField.forceActiveFocus(); renameField.selectAll(); }
        ColumnLayout {
            Controls.TextField {
                id: renameField
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                placeholderText: "Bookmark name"
                onTextChanged: renameDialog.error = ""
                onAccepted: renameDialog.footerActions[1].trigger()
            }
            Kirigami.InlineMessage {
                visible: renameDialog.error !== ""
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: renameDialog.error
            }
        }
    }
}
