import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// Compatibility shim over AlbumCell with the old card's inner margin (grid cells are sized with
// it). round = an artist circle. New code: use AlbumCell directly.
Item {
    id: card
    property string imageKey: ""
    property string title: ""
    property string subtitle: ""
    property string detail: ""
    property string badge: ""
    property bool round: false
    property bool playable: false
    property string fallbackIcon: ""
    property var artists: []
    property bool compilation: false
    property string menuKind
    property string menuOid
    property string menuKey
    signal clicked()
    signal playClicked()

    implicitWidth: 172
    implicitHeight: cell.implicitHeight + Kirigami.Units.smallSpacing * 2

    AlbumCell {
        id: cell
        anchors.fill: parent
        anchors.margins: Kirigami.Units.smallSpacing
        imageKey: card.imageKey
        title: card.title
        subtitle: card.subtitle
        detail: card.detail
        circle: card.round
        playable: card.playable
        artists: card.artists
        compilation: card.compilation
        menuKind: card.menuKind
        menuOid: card.menuOid
        menuKey: card.menuKey
        onClicked: card.clicked()
        onPlayClicked: card.playClicked()
    }
}
