import QtQuick
import Loom

// A streaming playlist as Roon's wide TIDAL card: the playlist art filling the card under
// a scrim, a "PLAYLIST" tag with the service mark, the name in the display face and a
// play button. Text sits on the photo, so it stays white in both themes.
Item {
    id: root
    property string imageKey
    property string title
    property bool tidal: true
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
    Rectangle { visible: root.activeFocus; z: 5; anchors.fill: parent; anchors.margins: -3; radius: 12; color: "transparent"; border.width: 2; border.color: Theme.primary }
    signal playClicked

    implicitWidth: 320
    implicitHeight: Math.round(width * 0.74)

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
    CoverArt {
        id: art
        anchors.fill: parent
        imageKey: root.imageKey
        requestSize: 640
        radius: Theme.radius("xl")
        placeholderIcon: "queue_music"
    }
    Rectangle {
        anchors.fill: parent
        radius: art.radius
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.55) }
            GradientStop { position: 0.6; color: Qt.rgba(0, 0, 0, 0.35) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.6) }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: art.radius
        color: "white"
        opacity: hover.hovered ? Ui.hoverOpacity : 0
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
    }
    Row {
        id: tag
        x: Ui.spacingL
        y: Ui.spacingL
        spacing: Ui.spacingS
        TidalMark { visible: root.tidal; size: 15; color: "white"; anchors.verticalCenter: parent.verticalCenter }
        StyledText {
            text: "PLAYLIST"
            color: "white"
            font.pixelSize: Ui.fontSizeSmall
            font.weight: Ui.fontWeightMedium
            font.letterSpacing: 0.8
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    StyledText {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Ui.spacingL
        anchors.top: tag.bottom
        anchors.topMargin: Ui.spacingL
        anchors.bottom: play.top
        anchors.bottomMargin: Ui.spacingS
        text: root.title
        color: "white"
        font.family: Ui.displayFamily(text)
        font.weight: Ui.displayWeight(text)
        font.pixelSize: root.width > 300 ? Ui.fontSizeXXLarge : Ui.fontSizeXLarge
        renderType: Text.QtRendering
        wrapMode: Text.WordWrap
        maximumLineCount: 3
        verticalAlignment: Text.AlignTop
    }
    DIconButton {
        id: play
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Ui.spacingL
        variant: "filled"
        icon: "play_arrow"
        iconFilled: true
        tooltip: "Play " + root.title
        onClicked: root.playClicked()
    }
    HoverHandler { id: hover }
}
