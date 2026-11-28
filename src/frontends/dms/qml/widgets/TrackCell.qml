import QtQuick
import Loom

// One track in a streaming shelf's three-column block (Roon: title and length, "on <album>",
// "by <artist>", the source marks). Click plays it; ⋯ is the track menu.
Item {
    id: root
    property string imageKey
    property string title
    property string album
    property string artist
    property string length
    property bool explicitContent: false
    property bool tidal: false
    property bool inLibrary: false
    signal clicked
    signal openAlbum
    signal openArtist
    signal menuRequested(Item anchor)

    implicitHeight: 64

    // The click target sits under the content: buttons and links on top take their own
    // clicks (a root TapHandler would fire for them too).
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.clicked() }
    Rectangle {
        anchors.fill: parent
        radius: Theme.radius("m")
        color: Theme.onSurface
        opacity: hover.hovered ? Ui.hoverOpacity : 0
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
    }
    HoverHandler { id: hover }
    CoverArt {
        id: art
        x: Ui.spacingXS
        width: 52
        height: 52
        anchors.verticalCenter: parent.verticalCenter
        imageKey: root.imageKey
        requestSize: 104
        radius: Theme.radius("s")
        placeholderIcon: "music_note"
    }
    Column {
        id: texts
        anchors.left: art.right
        anchors.leftMargin: Ui.spacingM
        anchors.right: side.left
        anchors.rightMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        Row {
            width: parent.width
            spacing: Ui.spacingXS
            StyledText {
                id: titleText
                width: Math.min(implicitWidth, parent.width - (badge.visible ? badge.width + parent.spacing : 0))
                text: root.title
                font.weight: Ui.fontWeightMedium
            }
            ExplicitBadge { id: badge; visible: root.explicitContent; anchors.verticalCenter: titleText.verticalCenter }
        }
        LinkText {
            width: Math.min(implicitWidth, parent.width)
            visible: root.album !== ""
            text: "on " + root.album
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            onActivated: root.openAlbum()
        }
        LinkText {
            width: Math.min(implicitWidth, parent.width)
            visible: root.artist !== ""
            text: "by " + root.artist
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            onActivated: root.openArtist()
        }
    }
    // Length on the title's line, the source marks under it.
    Column {
        id: side
        anchors.right: more.left
        anchors.top: texts.top
        spacing: Ui.spacingXS
        StyledText {
            anchors.right: parent.right
            height: titleText.height
            text: root.length
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            font.features: { "tnum": 1 }
        }
        Row {
            anchors.right: parent.right
            spacing: Ui.spacingXS
            TidalMark { visible: root.tidal; size: 13; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            DIcon { visible: root.inLibrary; name: "library_music"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant }
        }
    }
    DIconButton {
        id: more
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        icon: "more_horiz"
        tooltip: "More"
        opacity: hover.hovered ? 1 : 0
        enabled: hover.hovered
        onClicked: root.menuRequested(more)
    }
}
