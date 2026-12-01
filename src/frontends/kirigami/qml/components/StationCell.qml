import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// A Live Radio station tile (Roon's station card): the picture, the name, the place and the frequency. A click opens the
// station page (Router.window.go("station", {key})); the play button plays it (activateRow, the default stream). The
// right-click and long-press menu is the station menu. `row` is the list's station row.
AlbumCell {
    id: root
    property var row: ({})
    property string filter: ""
    imageKey: row.image || ""
    title: row.title || ""
    subtitle: row.subtitle || ""
    detail: row.detail || ""
    fallbackIcon: "radio"
    menuKind: "station"
    menuOid: row.oid || ""
    menuContext: "stationPage"
    menuKey: row.key || ""
    playable: true
    onClicked: if (Router.window) Router.window.go("station", { key: row.key || "", oid: row.oid || "" })
    onPlayClicked: Roon.activateRow(row)
}
