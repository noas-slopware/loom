import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's bookmarks dialogs (topbar.broo:1217-1385), kept on the Core like Roon does (Main: prop
// `bookmarks`, bookmarkAddPage / bookmarkRename / bookmarkDelete / bookmarkMove):
// - "add": the name ("Bookmark name"), Save / Cancel, "Enter a name for your bookmark" when empty;
// - "manage" (dialog_manage_bookmarks): a check box per bookmark (Ctrl+A all, Ctrl+D none), its name,
//   "Rename" (dialog_rename_bookmark: Save / Cancel), a drag handle to reorder, a delete bar for the
//   ticked ones; "You don't have any bookmarks" when empty.
// `bookmarks` rows are {id, name}.
LoomDialog {
    id: root
    property string mode: "add"          // "add" | "manage"
    property var bookmarks: []
    property string suggestedName: ""
    property var picked: ({})
    readonly property var pickedIds: bookmarks.filter(b => !!picked[b.id]).map(b => b.id)
    signal added(string name)
    signal renamed(string id, string name)
    signal removed(var ids)
    signal reordered(var ids)

    dialogWidth: 480
    onAboutToShow: { nameField.text = root.suggestedName; addError = false; picked = ({}); }
    onOpened: if (mode === "add") nameField.focusAndSelect()
    property bool addError: false
    function save() {
        if (nameField.text.trim() === "") { addError = true; return; }
        root.added(nameField.text.trim());
        root.close();
    }
    function selectAll(on) {
        const p = {};
        if (on) for (const b of bookmarks) p[b.id] = true;
        picked = p;
    }
    Shortcut { sequence: "Ctrl+A"; enabled: root.opened && root.mode === "manage"; onActivated: root.selectAll(true) }
    Shortcut { sequence: "Ctrl+D"; enabled: root.opened && root.mode === "manage"; onActivated: root.selectAll(false) }

    heading: root.mode === "add" ? "Add bookmark" : "Bookmarks"
    bodySpacing: Style.spacingL
    LoomTextField {
        id: nameField
        visible: root.mode === "add"
        width: parent.width
        labelText: "Bookmark name"
        isError: root.addError
        onEdited: root.addError = false
        onAccepted: root.save()
    }
    LineText {
        visible: root.mode === "add" && root.addError
        text: "Enter a name for your bookmark"
        color: Style.error
    }

    EmptyState { compact: true; visible: root.mode === "manage" && root.bookmarks.length === 0; width: parent.width; icon: "bookmark"; text: "You don't have any bookmarks" }
    // The delete bar (manage_bookmarks.delete_bar) while anything is ticked.
    Rectangle {
        visible: root.mode === "manage" && root.pickedIds.length > 0
        width: parent.width
        height: 48
        radius: Style.fullRadius(width, height)
        color: Style.secondaryContainer
        LineText { anchors.left: parent.left; anchors.leftMargin: Style.spacingL; anchors.verticalCenter: parent.verticalCenter; text: root.pickedIds.length + " selected"; color: Style.onSecondaryContainer }
        Row {
            anchors.right: parent.right; anchors.rightMargin: Style.spacingS; anchors.verticalCenter: parent.verticalCenter
            LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Delete"; iconName: "delete"; onClicked: { root.removed(root.pickedIds); root.picked = ({}); } }
            LoomIconButton { iconName: "close"; tooltipText: "Clear selection"; onClicked: root.picked = ({}) }
        }
    }
    Column {
            id: list
            width: parent.width
            spacing: 2
            Repeater {
                id: rep
                model: root.mode === "manage" ? root.bookmarks : []
                delegate: ListRow {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool on: !!root.picked[modelData.id]
                    width: list.width; height: 56
                    first: index === 0; last: index === root.bookmarks.length - 1
                    selected: on || handle.drag.active
                    z: handle.drag.active ? 10 : 0
                    onClicked: { const p = Object.assign({}, root.picked); p[modelData.id] = !row.on; root.picked = p; }
                    DIcon { id: tick; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: row.on ? "check_box" : "check_box_outline_blank"; filled: row.on; color: row.on ? Style.primary : Style.onSurfaceVariant }
                    LineText {
                        anchors.left: tick.right; anchors.leftMargin: Style.spacingM
                        anchors.right: renameBtn.left; anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.name
                        font.pixelSize: Style.fontSizeLarge
                    }
                    LoomButton { id: renameBtn; anchors.right: dragIcon.left; anchors.verticalCenter: parent.verticalCenter; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Rename"; onClicked: renameDlg.get().begin(row.modelData) }
                    // Roon's drag handle: drop on another row to move it there.
                    DIcon {
                        id: dragIcon
                        size: Style.iconSize
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        name: "drag_indicator"
                        color: Style.onSurfaceVariant
                        MouseArea {
                            id: handle
                            anchors.fill: parent; anchors.margins: -Style.spacingS
                            cursorShape: Qt.SizeVerCursor
                            property real startY: 0
                            drag.axis: Drag.YAxis
                            onPressed: ev => startY = ev.y
                            onReleased: ev => {
                                const step = Math.round((ev.y - startY) / (row.height + list.spacing));
                                const to = Math.max(0, Math.min(root.bookmarks.length - 1, row.index + step));
                                if (to === row.index) return;
                                const ids = root.bookmarks.map(b => b.id);
                                ids.splice(to, 0, ids.splice(row.index, 1)[0]);
                                root.reordered(ids);
                            }
                        }
                    }
                }
            }
        }
    buttons: [
        LoomButton { visible: root.mode === "add"; variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton {
                variant: root.mode === "add" ? "filled" : "text"
                text: root.mode === "add" ? "Save" : "Done"
                onClicked: root.mode === "add" ? root.save() : root.close()
            }
    ]

    // dialog_rename_bookmark.
    Lazy {
        id: renameDlg
        LoomDialog {
            id: renameDlg
            property string bid: ""
            property bool err: false
            heading: "Rename"
            function begin(b) { bid = b.id; renameField.text = b.name; err = false; open(); }
            onOpened: renameField.focusAndSelect()
            function save() {
                if (renameField.text.trim() === "") { err = true; return; }
                root.renamed(bid, renameField.text.trim());
                close();
            }
            LoomTextField { id: renameField; width: parent.width; labelText: "Bookmark name"; isError: renameDlg.err; onEdited: renameDlg.err = false; onAccepted: renameDlg.save() }
            LineText { visible: renameDlg.err; text: "Enter a name for your bookmark"; color: Style.error }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: renameDlg.close() },
                LoomButton { variant: "filled"; text: "Save"; onClicked: renameDlg.save() }
            ]
        }
    }
}
