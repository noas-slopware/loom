import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The top of every item menu, as Roon draws it (`trackMenu.menu.header`): the object (cover, round avatar for
// people) with its title and subtitle, and the heart at the right. `header.heart` is "favorite" (not a favourite
// yet), "unfavorite" (it is one) or "" (no heart). Until loomd's menu arrives the hint's own title and image fill it.
RowLayout {
    id: root
    property var header: ({})
    property var t: ({})
    property string kind: "track"
    readonly property string heart: String(root.header.heart || "")
    readonly property string title: String(root.header.title || root.t.title || "")
    readonly property string subtitle: String(root.header.subtitle || root.t.subtitle || "")
    readonly property string image: String(root.header.image || root.t.image || "")
    readonly property bool round: !!root.header.round || !!root.t.round
    signal heartClicked

    spacing: Kirigami.Units.largeSpacing

    Item {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 3
        Layout.preferredHeight: Kirigami.Units.gridUnit * 3
        PersonAvatar {
            anchors.fill: parent
            visible: root.round
            name: root.title
            imageKey: root.image
            requestSize: 150
        }
        CoverImage {
            anchors.fill: parent
            visible: !root.round
            imageKey: root.image
            requestSize: 150
            fallbackIcon: root.kind === "playlist" || root.kind === "queueAll" || root.kind === "mix" ? "view-media-playlist"
                        : root.kind === "work" || root.kind === "performance" ? "view-media-track"
                        : root.kind === "tag" ? "tag" : root.kind === "genre" ? "view-media-genre"
                        : root.kind === "station" ? "radio" : "media-optical-audio"
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 4
            type: Kirigami.Heading.Type.Primary
            text: root.title
            elide: Text.ElideRight
            maximumLineCount: 2
            wrapMode: Text.Wrap
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.kind === "queueAll"
                  ? (Ui.queueCounts().upcoming === 1 ? "1 upcoming item" : Ui.queueCounts().upcoming + " upcoming items")
                  : root.subtitle
            color: Kirigami.Theme.disabledTextColor
            elide: Text.ElideRight
        }
    }
    Controls.ToolButton {
        visible: root.heart !== ""
        readonly property bool fav: root.heart === "unfavorite"
        icon.name: fav ? "emblem-favorite" : "emblem-favorite-symbolic"
        icon.color: fav ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        checkable: false
        display: Controls.AbstractButton.IconOnly
        text: "Favorite"
        Layout.preferredWidth: Math.max(implicitWidth, Kirigami.Units.gridUnit * 2.75)
        Layout.preferredHeight: Math.max(implicitHeight, Kirigami.Units.gridUnit * 2.75)
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        onClicked: root.heartClicked()
    }
}
