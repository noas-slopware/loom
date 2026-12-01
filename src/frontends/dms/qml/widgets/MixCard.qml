import QtQuick
import Loom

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
    // Keyboard: Tab reaches it, Enter or Space opens it.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.clicked(); ev.accepted = true; } }
    Rectangle { visible: root.activeFocus; z: 5; anchors.fill: parent; anchors.margins: -3; radius: 12; color: "transparent"; border.width: 2; border.color: Theme.primary }
    signal playClicked

    implicitWidth: Ui.coverCell
    implicitHeight: cover.height + Ui.spacingS + texts.implicitHeight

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
        id: cover
        width: parent.width
        height: width
        imageKey: root.imageKey
        requestSize: 480
        placeholderIcon: "queue_music"
        Rectangle {
            anchors.fill: parent
            radius: cover.radius
            color: Theme.onSurface
            opacity: hover.hovered ? Ui.hoverOpacity : 0
            Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
        }
        DIconButton {
            anchors.centerIn: parent
            variant: "filled"
            icon: "play_arrow"
            iconFilled: true
            tooltip: "Play " + root.title
            onClicked: root.playClicked()
        }
    }
    Column {
        id: texts
        anchors.top: cover.bottom
        anchors.topMargin: Ui.spacingS
        width: parent.width
        StyledText { width: parent.width; text: root.title; font.weight: Ui.fontWeightMedium }
        StyledText {
            width: parent.width
            visible: text !== ""
            text: root.subtitle
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            maximumLineCount: 2
        }
    }
    HoverHandler { id: hover }
}
