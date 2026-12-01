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
    function pick(playlistOid) {
        close();
        if (root.oids.length > 0) { Roon.muse("itemAction", { kind: root.kind, oids: root.oids, action: "playlist", args: { playlist: playlistOid } }); return; }
        Roon.itemAction(root.kind, root.oid, "playlist", Object.assign({ playlist: playlistOid }, root.args));
    }
    function create() {
        const name = newName.text.trim();
        if (name === "")
            return;
        close();
        if (root.oids.length > 0) { Roon.muse("itemAction", { kind: root.kind, oids: root.oids, action: "newPlaylist", args: { name: name } }); return; }
        Roon.itemAction(root.kind, root.oid, "newPlaylist", Object.assign({ name: name }, root.args));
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
            model: root.targets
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
