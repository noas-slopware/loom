import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    // Right-click / touch long-press: the same menu the ⋯ opens, at the pointer. Set menuKind
    // (track, album, artist, playlist, work) and the item's oid; menuHint is what the row shows.
    property string menuKind
    property string menuOid
    property var menuHint: ({})
    signal contextRequested(real x, real y)
    signal clicked
    // Keyboard: Tab reaches it, Enter or Space opens it.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.clicked(); ev.accepted = true; } }
    Rectangle { visible: root.activeFocus; z: 5; anchors.fill: parent; anchors.margins: -3; radius: 12; color: "transparent"; border.width: 2; border.color: Style.primary }
    signal openAlbum
    signal openArtist
    signal menuRequested(Item anchor)

    implicitHeight: 64

    // The click target sits under the content: buttons and links on top take their own
    // clicks (a root TapHandler would fire for them too).
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { if (!ctx.consumeClick()) root.clicked(); } }
    ContextTap {
        id: ctx
        onRequested: (x, y) => {
            root.contextRequested(x, y);
            if (root.menuKind !== "")
                Ui.contextMenu(root.menuKind, root.menuOid, root, x, y, root.menuHint);
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: Style.cornerRadiusM
        color: Style.onSurface
        opacity: hover.hovered ? Style.stateLayerHover : 0
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects } }
    }
    HoverHandler { id: hover }
    CoverArt {
        id: art
        x: Style.spacingXS
        width: 52
        height: 52
        anchors.verticalCenter: parent.verticalCenter
        imageKey: root.imageKey
        requestSize: 104
        radius: Style.cornerRadiusS
        placeholderIcon: "music_note"
    }
    Column {
        id: texts
        anchors.left: art.right
        anchors.leftMargin: Style.spacingM
        anchors.right: side.left
        anchors.rightMargin: Style.spacingM
        anchors.verticalCenter: parent.verticalCenter
        Row {
            width: parent.width
            spacing: Style.spacingXS
            LineText {
                id: titleText
                width: Math.min(implicitWidth, parent.width - (badge.visible ? badge.width + parent.spacing : 0))
                text: root.title
                font.weight: Style.fontWeightMedium
            }
            ExplicitBadge { id: badge; visible: root.explicitContent; anchors.verticalCenter: titleText.verticalCenter }
        }
        LinkText {
            width: Math.min(implicitWidth, parent.width)
            visible: root.album !== ""
            text: "on " + root.album
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            onActivated: root.openAlbum()
        }
        LinkText {
            width: Math.min(implicitWidth, parent.width)
            visible: root.artist !== ""
            text: "by " + root.artist
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            onActivated: root.openArtist()
        }
    }
    // Length on the title's line, the source marks under it.
    Column {
        id: side
        anchors.right: more.left
        anchors.top: texts.top
        spacing: Style.spacingXS
        LineText {
            anchors.right: parent.right
            height: titleText.height
            text: root.length
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            font.features: { "tnum": 1 }
        }
        Row {
            anchors.right: parent.right
            spacing: Style.spacingXS
            TidalMark { visible: root.tidal; size: 13; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            DIcon { visible: root.inLibrary; name: "library_music"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant }
        }
    }
    LoomIconButton {
        id: more
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        iconName: "more_horiz"
        tooltipText: "More"
        opacity: hover.hovered ? 1 : 0
        enabled: hover.hovered
        onClicked: root.menuRequested(more)
    }
}
