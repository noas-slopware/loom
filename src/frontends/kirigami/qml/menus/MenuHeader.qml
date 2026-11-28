import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The top of every ⋯ menu (Roon's add menu): what the menu is about with its cover (a circle for
// people), name and subtitle, and the heart with its current state. `t` is Roon.trackMenu.
RowLayout {
    id: root
    property var t: ({})
    property string kind: "track"
    readonly property bool hasHeart: kind === "track" || kind === "queue" || kind === "album" || kind === "artist"
    signal heartClicked

    spacing: Kirigami.Units.largeSpacing

    Item {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 3
        Layout.preferredHeight: Kirigami.Units.gridUnit * 3
        PersonAvatar {
            anchors.fill: parent
            visible: !!root.t.round
            name: root.t.title || ""
            imageKey: root.t.image || ""
            requestSize: 150
        }
        CoverImage {
            anchors.fill: parent
            visible: !root.t.round
            imageKey: root.t.image || ""
            requestSize: 150
            fallbackIcon: root.kind === "playlist" || root.kind === "queueAll" ? "view-media-playlist" : root.kind === "work" ? "view-media-track" : "media-optical-audio"
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 4
            type: Kirigami.Heading.Type.Primary
            text: root.t.title || ""
            elide: Text.ElideRight
            maximumLineCount: 2
            wrapMode: Text.Wrap
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.kind === "queueAll"
                  ? (root.t.upcoming === 1 ? "1 upcoming item" : (root.t.upcoming || 0) + " upcoming items")
                  : (root.t.subtitle || "")
            color: Kirigami.Theme.disabledTextColor
            elide: Text.ElideRight
        }
    }
    Controls.ToolButton {
        visible: root.hasHeart
        readonly property bool fav: !!root.t.favorite
        icon.name: fav ? "emblem-favorite" : "emblem-favorite-symbolic"
        icon.color: fav ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        checkable: false
        display: Controls.AbstractButton.IconOnly
        text: fav ? "Remove from favorites" : "Add to favorites"
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: text
        onClicked: root.heartClicked()
    }
}
