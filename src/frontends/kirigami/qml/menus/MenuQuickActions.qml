import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's three quick actions: Add to library / Add to playlist / Add to Listen Later (disabled
// when they don't apply, as in Roon).
RowLayout {
    id: root
    property var t: ({})
    property string kind: "track"
    readonly property bool trackLike: kind === "track" || kind === "queue"
    signal chosen(string action)

    spacing: Kirigami.Units.smallSpacing

    Repeater {
        model: [
            { icon: "bookmark-new", text: "Library", name: "Add to library", action: "addLibrary",
              ok: !root.t.inLibrary && !!root.t.service },
            { icon: "media-playlist-append", text: "Playlist", name: "Add to playlist", action: "playlist", ok: true },
            { icon: "clock", text: "Listen Later", name: "Add to Listen Later", action: "listenLater",
              ok: (root.trackLike || root.kind === "album" || root.kind === "artist") && !root.t.listenLater }
        ]
        delegate: Controls.ToolButton {
            required property var modelData
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            enabled: modelData.ok
            display: Controls.AbstractButton.TextUnderIcon
            icon.name: modelData.icon
            text: modelData.text
            Accessible.name: modelData.name
            Controls.ToolTip.visible: hovered
            Controls.ToolTip.text: modelData.name
            onClicked: root.chosen(modelData.action)
        }
    }
}
