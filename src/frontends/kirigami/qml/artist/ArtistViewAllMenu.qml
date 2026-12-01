import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's menu_artist_view_all: "View all tracks" opens the track browser and "View all albums" the album browser, both
// with this performer as the Focus value (the same view the item menu's "View tracks in library" opens).
// performerOid is the artist's PerformerLite oid; the page finds it from the artist's own track rows. Without one the
// button opens the artist's item menu instead, which carries the same two entries.
Controls.ToolButton {
    id: root
    property string performerOid: ""
    property string performerName: ""
    icon.name: "view-list-details"
    text: "View all"
    display: Controls.AbstractButton.TextBesideIcon
    down: menu.visible
    Accessible.role: Accessible.ButtonMenu

    function show(page) {
        if (root.performerOid === "") {
            Router.window.openContextMenu("artist", "", { context: "artistPage", title: root.performerName });
            return;
        }
        const view = { focus: [{ column: "performers", id: String(root.performerOid), text: root.performerName, exclude: false }], favorites: false, filter: "" };
        if (page === "albums")
            Roon.setAlbumsView(view);
        else
            Roon.setBrowserView("tracks", view);
        Router.window.showPage(page, "");
    }
    // Screenshot hook.
    function openMenu() { menu.popup(root, 0, root.height); }

    onClicked: menu.popup(root, 0, root.height)
    SheetMenu {
        id: menu
        Controls.MenuItem { text: "View all tracks"; icon.name: "view-media-track"; onTriggered: root.show("tracks") }
        Controls.MenuItem { text: "View all albums"; icon.name: "media-album-cover"; onTriggered: root.show("albums") }
    }
}
