import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The folder tree of Roon's move dialogs (dialog_move_folders, dialog_playlist_folder_browser): "Playlists" (the root) and
// every custom folder under it, indented by depth, one row each; the folder being moved and everything inside it are shown
// but cannot be picked (Roon's $can_move). picked(id) says which row was chosen ("" = the root).
Column {
    id: root
    property string selected: ""
    property string excludeId: ""
    signal picked(string id)
    spacing: 2

    function inside(f) {
        if (root.excludeId === "") return false;
        const all = Roon.playlistFolders || [];
        let cur = f;
        for (let guard = 0; cur && guard < 16; guard++) {
            if (cur.id === root.excludeId) return true;
            cur = cur.parentId ? all.find(x => x.id === cur.parentId) : null;
        }
        return false;
    }
    readonly property var rows: build(Roon.playlistFolders || [])
    function build(all) {
        const out = [{ id: "", name: "Playlists", depth: 0, disabled: false }];
        const walk = (parent, depth) => {
            const kids = all.filter(f => !!f.custom && (f.parentId || "") === parent)
                            .sort((a, b) => String(a.name || "").localeCompare(String(b.name || "")));
            for (const f of kids) {
                out.push({ id: f.id, name: f.name || "", depth: depth, disabled: root.inside(f) });
                walk(f.id, depth + 1);
            }
        };
        walk("", 1);
        return out;
    }

    Repeater {
        model: root.rows
        delegate: ListRow {
            required property var modelData
            required property int index
            width: root.width
            height: 52
            first: index === 0
            last: index === root.rows.length - 1
            selected: root.selected === modelData.id
            enabled: !modelData.disabled
            opacity: enabled ? 1 : 0.38
            onClicked: root.picked(modelData.id)
            DIcon {
                id: ficon
                size: Style.iconSize
                x: modelData.depth * Style.spacingXL
                anchors.verticalCenter: parent.verticalCenter
                name: modelData.id === "" ? "queue_music" : "folder"
                color: Style.onSurfaceVariant
            }
            LineText {
                anchors.left: ficon.right; anchors.leftMargin: Style.spacingM
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: modelData.name
            }
        }
    }
}
