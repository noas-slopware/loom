import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    Rectangle { visible: root.activeFocus; z: 5; anchors.fill: parent; anchors.margins: -3; radius: 12; color: "transparent"; border.width: 2; border.color: Style.primary }

    implicitHeight: col.implicitHeight + Style.spacingL * 2
    radius: Style.cornerRadiusL
    color: Style.hostChipSurface
    Column {
        id: col
        x: Style.spacingL
        y: Style.spacingL
        width: parent.width - Style.spacingL * 2
        spacing: Style.spacingXS
        LineText {
            width: parent.width
            text: root.work.title || ""
            font.pixelSize: Style.fontSizeLarge
            font.weight: Style.fontWeightMedium
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        LineText {
            width: parent.width
            visible: root.detailed && text !== ""
            text: root.work.form || ""
            color: Style.onSurfaceVariant
        }
        LineText {
            width: parent.width
            visible: text !== ""
            text: root.work.composed || ""
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
        }
        LineText {
            width: parent.width
            visible: root.detailed && text !== ""
            topPadding: Style.spacingXS
            text: root.work.description || ""
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Style.onSurfaceVariant
        }
    }
    StateLayer { id: area; cornerRadius: root.radius; anchors.fill: parent; onClicked: { if (!ctx.consumeClick()) root.clicked(); } }
    ContextTap {
        id: ctx
        onRequested: (x, y) => {
            root.contextRequested(x, y);
            if (root.menuKind !== "")
                Ui.contextMenu(root.menuKind, root.menuOid, root, x, y, root.menuHint);
        }
    }
}
