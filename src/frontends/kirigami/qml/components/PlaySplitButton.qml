import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Play now ▾" split button: the main (highlighted) button plays now, the arrow opens
// Roon's play options for that kind of thing (verified against the survey + DMS):
//   album    Play now / Shuffle / Add next / Queue / Start radio
//   artist   Play now / Start radio
//   work     Play now / Add next / Queue
//   genre    Play now / Shuffle / Start radio
//   tag      Play now / Shuffle / Start radio
//   playlist Play now / Shuffle / Add next / Queue
//   folder   Play now / Shuffle / Add next / Queue
// play(how) with how = now | shuffle | next | queue | radio; the page calls the right Roon.play*.
// `hows` overrides the list for a kind not above.
RowLayout {
    id: root
    property string kind: "album"
    property var hows: null
    property string text: "Play now"
    signal play(string how)

    readonly property var names: ({ now: "Play now", shuffle: "Shuffle", next: "Add next", queue: Ui.queueLabel(), radio: "Start radio",
                                    nowFromHere: "Play from here", nextFromHere: "Add next from here", queueFromHere: "Queue from here" })
    // Roon's Play actions (Settings > Play actions, loomd's playActions): the category of this kind of page.
    readonly property var category: ({ album: "albums", playlist: "playlists", work: "compositions", artist: "composers_artists", tag: "tags" })[kind] || ""
    readonly property var roonItems: {
        const cats = (Roon.playActions && Roon.playActions.categories) || [];
        const c = cats.find(x => x.id === root.category);
        return c ? (c.items || []).filter(h => root.defaults.indexOf(h) >= 0 || root.kind === "tag") : null;
    }
    readonly property var icons: ({ now: "media-playback-start", shuffle: "media-playlist-shuffle", next: "media-skip-forward",
                                    queue: "list-add", radio: "radio" })
    // Settings > Play actions narrows the list and picks what the main button does.
    readonly property var options: roonItems !== null ? roonItems : PlayActions.options(kind, defaults)
    readonly property string oneClick: roonItems !== null ? (roonItems[0] || "") : PlayActions.oneClick(kind, options)
    readonly property var defaults: hows || ({
        album: ["now", "shuffle", "next", "queue", "radio"],
        artist: ["now", "radio"],
        work: ["now", "next", "queue"],
        genre: ["now", "shuffle", "radio"],
        tag: ["now", "shuffle", "radio"],
        playlist: ["now", "shuffle", "next", "queue"],
        folder: ["now", "shuffle", "next", "queue"]
    })[kind] || ["now"]
    function openMenu() { menu.popup(arrow, 0, arrow.height); }

    spacing: 0

    // No Play actions left for this category: Roon's empty play menu.
    Controls.Button {
        visible: root.oneClick === ""
        icon.name: "configure"
        text: "No Play actions available"
        onClicked: noPlay.popup(this, 0, height)
        SheetMenu {
            id: noPlay
            Controls.MenuItem { enabled: false; text: "No Play actions available" }
            Controls.MenuItem {
                icon.name: "configure"
                text: "Visit Settings to customize Play actions."
                onTriggered: if (Router.window) Router.window.go("settings", { section: "playactions" })
            }
        }
    }
    Controls.Button {
        id: main
        visible: root.oneClick !== ""
        highlighted: true
        text: root.oneClick === "now" ? root.text : root.names[root.oneClick]
        icon.name: root.icons[root.oneClick] || "media-playback-start"
        onClicked: root.play(root.oneClick)
    }
    Controls.Button {
        id: arrow
        visible: root.oneClick !== "" && root.options.length > 1
        highlighted: true
        icon.name: "arrow-down"
        display: Controls.AbstractButton.IconOnly
        text: "Play options"
        Layout.leftMargin: 1
        Layout.preferredWidth: implicitHeight
        down: menu.visible
        Accessible.role: Accessible.ButtonMenu
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: root.openMenu()
    }
    SheetMenu {
        id: menu
        Repeater {
            model: root.options
            delegate: Controls.MenuItem {
                required property string modelData
                text: root.names[modelData] || modelData
                icon.name: root.icons[modelData] || ""
                onTriggered: root.play(modelData)
            }
        }
    }
}
