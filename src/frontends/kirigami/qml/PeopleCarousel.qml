import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A shelf of people (artists, composers, members) as circles. rows: [{ key, name | title, image,
// subtitle }]; the subtitle ("If you like A, B, and C") may take two lines.
Shelf {
    id: shelf
    property var rows: []
    property int subtitleLines: 2
    // custom: a tap emits personClicked instead of opening the artist (a composer's top performers open their recordings of him).
    property bool custom: false
    signal personClicked(var person)
    model: rows
    itemWidth: Kirigami.Units.gridUnit * 8
    readonly property bool hasSubtitle: (rows || []).some(r => !!r.subtitle)
    itemHeight: itemWidth + Kirigami.Units.gridUnit * (!hasSubtitle ? 2.6 : subtitleLines > 1 ? 4.2 : 3.4)
    delegate: AlbumCell {
        required property var modelData
        width: shelf.itemWidth
        height: shelf.itemHeight
        circle: true
        imageKey: modelData.image || ""
        title: modelData.title || modelData.name || ""
        subtitle: modelData.subtitle || ""
        subtitleLines: shelf.subtitleLines
        menuKind: "artist"
        menuOid: modelData.oid || ""
        onClicked: if (shelf.custom) shelf.personClicked(modelData); else Router.go("artist", modelData.key)
    }
}
