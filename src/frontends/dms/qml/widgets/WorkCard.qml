import QtQuick
import Loom

// A composition as a card (Roon's work cards: title, "Composed 1904"; the COMPOSITIONS list adds
// the form and Roon's blurb). work: { key, title, form, composed, description }.
Rectangle {
    id: root
    property var work: ({})
    property bool detailed: false   // form line + two lines of the blurb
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

    implicitHeight: col.implicitHeight + Ui.spacingL * 2
    radius: Theme.radius("l")
    color: Theme.surfaceContainerLow
    StateLayer { radius: root.radius; hovered: area.containsMouse; pressed: area.pressed }
    Column {
        id: col
        x: Ui.spacingL
        y: Ui.spacingL
        width: parent.width - Ui.spacingL * 2
        spacing: Ui.spacingXS
        StyledText {
            width: parent.width
            text: root.work.title || ""
            font.pixelSize: Ui.fontSizeLarge
            font.weight: Ui.fontWeightMedium
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        StyledText {
            width: parent.width
            visible: root.detailed && text !== ""
            text: root.work.form || ""
            color: Theme.onSurfaceVariant
        }
        StyledText {
            width: parent.width
            visible: text !== ""
            text: root.work.composed || ""
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
        }
        StyledText {
            width: parent.width
            visible: root.detailed && text !== ""
            topPadding: Ui.spacingXS
            text: root.work.description || ""
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Theme.onSurfaceVariant
        }
    }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!ctx.consumeClick()) root.clicked(); } }
    ContextTap {
        id: ctx
        onRequested: (x, y) => {
            root.contextRequested(x, y);
            if (root.menuKind !== "")
                Ui.contextMenu(root.menuKind, root.menuOid, root, x, y, root.menuHint);
        }
    }
}
