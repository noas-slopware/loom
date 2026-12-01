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
    function pick(playlistOid) {
        close();
        root.send("playlist", extra({ playlist: playlistOid }));
    }
    function create() {
        const name = newName.text.trim();
        if (name === "")
            return;
        close();
        root.send("newPlaylist", extra({ name: name }));
    }

    title: "Add to playlist"
    preferredWidth: Kirigami.Units.gridUnit * 24
    preferredHeight: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: 0
        RowLayout {
            visible: root.canCreate
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.TextField {
                id: newName
                Layout.fillWidth: true
                placeholderText: "New playlist"
                onAccepted: root.create()
            }
            Controls.Button {
                text: "Create"
                icon.name: "list-add"
                highlighted: true
                enabled: newName.text.trim() !== ""
                onClicked: root.create()
            }
        }
        Kirigami.Separator { Layout.fillWidth: true; visible: root.canCreate }
        Repeater {
            model: root.targets
            delegate: Controls.ItemDelegate {
                id: pl
                required property var modelData
                Layout.fillWidth: true
                onClicked: root.pick(modelData.oid)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    CoverImage {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                        imageKey: pl.modelData.image || ""
                        requestSize: 96
                        fallbackIcon: "view-media-playlist"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: pl.modelData.title || ""; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: pl.modelData.subtitle || ""
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
        Controls.Label {
            visible: root.targets.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: root.canCreate ? "No playlists here yet. Name a new one above." : "No playlists here yet."
        }
    }
}
