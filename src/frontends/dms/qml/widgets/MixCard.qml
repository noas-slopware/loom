import QtQuick
import Loom
import qs.DCommon.Common

// A TIDAL mix (Roon's tidal_mix_card): square mosaic art with the play button on it,
// the mix name, and "A, B, C, and more" from its sample artists.
Item {
    id: root
    property string imageKey
    property string title
    property string subtitle
    // Right-click / touch long-press: the same menu the ⋯ opens, at the pointer. Set menuKind
    // (track, album, artist, playlist, work) and the item's oid; menuHint is what the row shows.
    property string menuKind
    property string menuOid
    property var menuHint: ({})
    signal contextRequested(real x, real y)
    signal clicked
    signal playClicked

    implicitWidth: Ui.coverCell
    implicitHeight: cover.height + Style.spacingS + texts.implicitHeight

    TileSurface {
        id: surface
        lit: hover.hovered
        menuKind: root.menuKind
        menuOid: root.menuOid
        menuHint: root.menuHint
        Accessible.name: root.title
        onActivated: root.clicked()
        onContextRequested: (x, y) => root.contextRequested(x, y)
    }
    Item {
        id: cover
        width: parent.width
        height: width
        CoverArt {
            anchors.fill: parent
            anchors.margins: surface.drawIn
            radius: Style.cornerRadiusL
            imageKey: root.imageKey
            requestSize: 480
            placeholderIcon: "queue_music"
        }
        LoomIconButton {
            anchors.centerIn: parent
            variant: "filled"
            iconName: "play_arrow"
            iconFilled: true
            tooltipText: "Play " + root.title
            onClicked: root.playClicked()
        }
    }
    Column {
        id: texts
        anchors.top: cover.bottom
        anchors.topMargin: Style.spacingS
        width: parent.width
        LineText { width: parent.width; text: root.title; font.weight: Style.fontWeightMedium }
        LineText {
            width: parent.width
            visible: text !== ""
            text: root.subtitle
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            wrapMode: Text.WordWrap
            maximumLineCount: 2
        }
    }
    HoverHandler { id: hover; margin: Style.spacingS }
}
