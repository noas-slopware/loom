import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Albums as a wrapping grid of Roon's cells; with limitRows only that many rows show, the rest
// behind "Show more" (Roon's discography groups). rows: [{ key, title, artist, image, format, compilation }].
ColumnLayout {
    id: root
    property var rows: []
    property int limitRows: 0
    property bool expanded: false
    property real minCell: people ? Kirigami.Units.gridUnit * 7.5 : Kirigami.Units.gridUnit * 9.5
    property bool playable: true
    property bool people: false          // circles that open the artist (tag sections: artists, composers)
    readonly property int columns: Math.max(2, Math.floor((width + spacing) / (minCell + spacing)))
    readonly property real cell: Math.floor((width - flow.spacing * (columns - 1)) / columns)
    readonly property int limit: limitRows > 0 ? limitRows * columns : 0
    readonly property bool capped: limit > 0 && (rows || []).length > limit

    spacing: Kirigami.Units.smallSpacing

    Flow {
        id: flow
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing
        Repeater {
            model: root.capped && !root.expanded ? (root.rows || []).slice(0, root.limit) : (root.rows || [])
            delegate: AlbumCell {
                required property var modelData
                width: root.cell
                imageKey: modelData.image || ""
                title: modelData.title || ""
                subtitle: modelData.artist || ""
                detail: modelData.format || modelData.detail || ""
                overline: modelData.overline || ""
                compilation: !!modelData.compilation
                rating: modelData.rating === undefined ? -1 : modelData.rating
                ratingMine: modelData.ratingMine !== false
                isPick: !!modelData.isPick
                explicitContent: !!modelData.explicit
                inLibrary: !!modelData.inLibrary
                circle: root.people
                playable: root.playable && !root.people
                menuKind: root.people ? "artist" : "album"
                menuOid: modelData.oid || ""
                menuKey: modelData.key
                onClicked: Router.go(root.people ? "artist" : "album", modelData.key, modelData.openFrom)
                onPlayClicked: Roon.playAlbum(modelData.key, "now")
            }
        }
    }
    Controls.Button {
        Layout.alignment: Qt.AlignHCenter
        visible: root.capped
        flat: true
        text: root.expanded ? "Show less" : "Show more"
        icon.name: root.expanded ? "arrow-up" : "arrow-down"
        onClicked: root.expanded = !root.expanded
    }
}
