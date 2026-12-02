import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's folder browser dialogs for the playlist browser, one dialog for four jobs (LB-101, LB-102):
//   folder    "Move folder" (dialog_move_folders): the folder tree starting at the folder's parent, "New folder" link (Roon
//             folders only), "Move here" (off when the target is the folder itself or inside it: $can_move), "Cancel".
//   playlist  "Move playlist" with "Move here" (dialog_playlist_folder_browser).
//   copy      "Copy playlist" with "Copy here".
//   select    "Select folder": the pick comes back through picked(folderId).
// Moving a folder shows Roon's tree: it starts at the folder's parent and lists folders and playlists, a folder opens with its
// chevron and a click picks it as the target. The other jobs walk into a folder by clicking it; the path on top goes back up.
// A TIDAL or other service folder cannot hold anything.
SheetDialog {
    id: dlg
    property string mode: "folder"
    property string subject: ""          // the folder's id, or the playlist's oid
    property string subjectName: ""
    property string copyName: ""         // copy mode: the new playlist's name (`$name_if_single_playlist`, suggested "<name> (copy)")
    property string at: ""               // the folder being looked into ("" = the root, "Playlists")
    property string target: ""           // folder mode: the folder picked in the tree ("" = the root)
    property string startId: ""          // folder mode: where the tree starts (the folder's parent)
    property var openIds: ({})           // folder mode: the folders opened in the tree, id -> true
    signal picked(string folderId)

    readonly property var all: Roon.playlistFolders || []
    function byId(id) { return all.find(f => f.id === id) || null; }
    // My Playlists › parent › ... › at, as [{id, name}] (the root is implied).
    function crumbs() {
        const out = [];
        let f = byId(at);
        for (let guard = 0; f && guard < 12; guard++) {
            out.unshift(f);
            f = f.parentId ? byId(f.parentId) : null;
        }
        return out;
    }
    function isInside(id, ancestor) {
        let f = byId(id);
        for (let guard = 0; f && guard < 12; guard++) {
            if (f.id === ancestor)
                return true;
            f = f.parentId ? byId(f.parentId) : null;
        }
        return false;
    }
    readonly property var here: byId(at)
    readonly property bool canHold: at === "" || (!!here && !!here.custom)
    // $can_move: not the folder itself or inside it.
    readonly property var targetFolder: byId(target)
    // Folder mode: Roon's $can_move, the picked folder must take things in and not be the folder itself or inside it.
    readonly property bool canMove: mode === "folder"
        ? canMoveInto && target !== subject && !isInside(target, subject)
        : canHold
    readonly property var children: all.filter(f => (f.parentId || "") === at)
    readonly property string verb: mode === "copy" ? "Copy here" : mode === "select" ? "Select" : "Move here"

    // Folder mode: something can go into the picked folder (Roon folders only, the root counts).
    readonly property bool canMoveInto: target === "" || (!!targetFolder && !!targetFolder.custom)
    function toggleOpen(id) {
        const m = Object.assign({}, openIds);
        if (m[id]) delete m[id]; else m[id] = true;
        openIds = m;
    }
    function playlistsIn(folderId) {
        const out = [];
        const model = Roon.railPlaylists;
        for (let i = 0; i < model.count; i++) {
            const r = model.get(i);
            if ((r.folderId || "") === folderId)
                out.push(r);
        }
        return out;
    }
    // The tree flattened for the list: the folder's parent first, then what is open below it.
    readonly property var treeRows: {
        void Roon.railPlaylists.count;
        const out = [];
        const rootRow = byId(startId);
        out.push({ kind: "folder", id: startId, name: rootRow ? rootRow.name : "Playlists", depth: 0, root: true, opened: true,
                   hasKids: true, custom: true, folderType: rootRow ? rootRow.folderType : 0 });
        const walk = (parent, depth) => {
            if (depth > 12)
                return;
            const subs = all.filter(f => (f.parentId || "") === parent);
            subs.sort((a, b) => (!!b.custom - !!a.custom) || String(a.name || "").localeCompare(String(b.name || "")));
            for (const f of subs) {
                const kids = playlistsIn(f.id).length > 0 || all.some(x => (x.parentId || "") === f.id);
                const opened = !!openIds[f.id];
                out.push({ kind: "folder", id: f.id, name: f.name || "", depth: depth, root: false, opened: opened, hasKids: kids,
                           custom: !!f.custom, folderType: f.folderType || 0 });
                if (opened)
                    walk(f.id, depth + 1);
            }
            for (const p of playlistsIn(parent))
                out.push({ kind: "playlist", id: String(p.oid || ""), name: p.title || "", depth: depth, root: false, opened: false,
                           hasKids: false, custom: false, smart: !!p.smart });
        };
        walk(startId, 1);
        return out;
    }

    function openFolder(folderId) {
        const f = byId(folderId);
        mode = "folder";
        subject = folderId;
        subjectName = f ? f.name : "";
        at = f ? (f.parentId || "") : "";
        startId = at;
        target = at;
        openIds = ({});
        open();
    }
    function openPlaylist(oid, how) {
        mode = how || "playlist";
        subject = oid;
        const row = Roon.playlistRow(oid) || ({});
        subjectName = row.title || "";
        copyName = mode === "copy" ? subjectName + " (copy)" : "";
        at = row.folderId || "";
        open();
    }
    function openSelect() { mode = "select"; subject = ""; subjectName = ""; at = ""; open(); }
    function submit() {
        if (!canMove)
            return;
        if (mode === "folder")
            Roon.muse("playlistFolderMove", { folder: subject, destination: target });
        else if (mode === "playlist")
            Roon.movePlaylist(subject, at);
        else if (mode === "copy")
            Roon.muse("copyPlaylistToFolder", copyName.trim() !== "" ? { oid: subject, folder: at, name: copyName.trim() } : { oid: subject, folder: at });
        else
            picked(at);
        close();
    }

    title: mode === "folder" ? "Move folder" : mode === "playlist" ? "Move playlist" : mode === "copy" ? "Copy playlist" : "Select folder"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dlg.close() },
        Kirigami.Action { text: dlg.verb; icon.name: "dialog-ok"; enabled: dlg.canMove; onTriggered: dlg.submit() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            visible: dlg.subjectName !== ""
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: dlg.subjectName
            elide: Text.ElideRight
        }
        Controls.TextField {
            visible: dlg.mode === "copy"
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            placeholderText: "Name of the copy"
            text: dlg.copyName
            onTextEdited: dlg.copyName = text
        }
        RowLayout {
            visible: dlg.mode !== "folder"
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            // Where you are, as Roon's path with arrows: Playlists › A › B.
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                LinkText {
                    text: "Playlists"
                    href: dlg.at === "" ? "" : "x"
                    routed: false
                    baseColor: dlg.at === "" ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    onActivated: dlg.at = ""
                }
                Repeater {
                    model: dlg.crumbs()
                    delegate: Row {
                        id: crumb
                        required property var modelData
                        required property int index
                        readonly property bool current: index === dlg.crumbs().length - 1
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon { width: Kirigami.Units.iconSizes.small; height: width; source: "go-next"; isMask: true; color: Kirigami.Theme.disabledTextColor; anchors.verticalCenter: parent.verticalCenter }
                        LinkText {
                            text: crumb.modelData.name
                            href: crumb.current ? "" : "x"
                            routed: false
                            baseColor: crumb.current ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                            onActivated: dlg.at = crumb.modelData.id
                        }
                    }
                }
            }
            // "New folder" (move_folders_new_folder): opens the new-folder dialog inside the folder being looked at.
            Kirigami.LinkButton {
                visible: dlg.canHold
                text: "New folder"
                onClicked: root.openCreateFolder(dlg.at)
            }
        }
        Kirigami.Separator { visible: dlg.mode !== "folder"; Layout.fillWidth: true }
        ListView {
            id: tree
            visible: dlg.mode !== "folder"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 16, Math.max(Kirigami.Units.gridUnit * 5, contentHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: dlg.children
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: item
                required property var modelData
                // A folder you are moving cannot be walked into (nothing can go inside itself), nor a service folder.
                readonly property bool blocked: !modelData.custom || (dlg.mode === "folder" && (modelData.id === dlg.subject || dlg.isInside(modelData.id, dlg.subject)))
                width: ListView.view.width
                enabled: !blocked
                onClicked: dlg.at = modelData.id
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon { source: "folder"; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Layout.preferredWidth }
                    Controls.Label { Layout.fillWidth: true; text: item.modelData.name || ""; elide: Text.ElideRight }
                    Controls.Label { text: Ui.plural(item.modelData.count || 0, "playlist"); color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    Kirigami.Icon { source: "go-next"; isMask: true; color: Kirigami.Theme.disabledTextColor; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                }
            }
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: tree.count === 0
                text: dlg.canHold ? "No folders here." : "This folder cannot hold folders."
            }
        }

        // Roon's tree (dialog_move_folders): the folder's parent on top, its folders and playlists under it.
        RowLayout {
            visible: dlg.mode === "folder"
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            Item { Layout.fillWidth: true }
            // "New folder" (move_folders_new_folder, Roon folders only): opens the new-folder dialog inside the picked folder.
            Kirigami.LinkButton {
                visible: dlg.canMoveInto
                text: "New folder"
                onClicked: root.openCreateFolder(dlg.target)
            }
        }
        Kirigami.Separator { visible: dlg.mode === "folder"; Layout.fillWidth: true }
        ListView {
            id: folderTree
            visible: dlg.mode === "folder"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 16, Math.max(Kirigami.Units.gridUnit * 5, contentHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: dlg.treeRows
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: node
                required property var modelData
                readonly property bool isFolder: modelData.kind === "folder"
                readonly property bool picked: isFolder && modelData.id === dlg.target
                width: ListView.view.width
                // A playlist is only shown, so you see what is in the folder. A folder that cannot hold anything (TIDAL,
                // Qobuz...) opens but cannot be picked.
                enabled: isFolder
                highlighted: picked
                leftPadding: Kirigami.Units.largeSpacing + modelData.depth * Kirigami.Units.iconSizes.smallMedium
                onClicked: if (modelData.custom) dlg.target = modelData.id; else dlg.toggleOpen(modelData.id)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.ToolButton {
                        visible: node.modelData.hasKids && !node.modelData.root
                        icon.name: node.modelData.opened ? "arrow-down" : "arrow-right"
                        display: Controls.AbstractButton.IconOnly
                        text: node.modelData.opened ? "Collapse" : "Expand"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                        onClicked: dlg.toggleOpen(node.modelData.id)
                    }
                    Item { visible: !node.modelData.hasKids || node.modelData.root; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium }
                    FolderTypeIcon {
                        visible: node.isFolder
                        folderType: Number(node.modelData.folderType || 0)
                        size: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredWidth: size
                        Layout.preferredHeight: size
                    }
                    Kirigami.Icon {
                        visible: !node.isFolder
                        source: node.modelData.smart ? "tools-wizard" : "view-media-playlist"
                        isMask: true
                        color: Kirigami.Theme.disabledTextColor
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: node.modelData.name
                        elide: Text.ElideRight
                        color: node.isFolder ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }
}
