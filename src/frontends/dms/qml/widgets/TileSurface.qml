import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// What a tile stands on, dux-music's MediaTile: nothing at rest, a rounded surface a step larger than the art under the
// pointer, the primary container while the queue plays from it; a press draws the art in. It reaches into the gap between
// tiles, so the art keeps the tile's own width. Click, keys and the item's menu are here, for every kind of tile.
StyledButton {
    id: root
    property bool lit: hovered          // the tile's own HoverHandler: a button on the art keeps the surface lit
    property bool playing: false
    property bool onAccent: false
    property string menuKind
    property string menuOid
    property var menuHint: ({})
    property bool selectable: false
    readonly property real drawIn: feedback.inset
    readonly property real reach: Style.spacingS
    readonly property bool hasMenu: menuKind !== ""
    signal activated
    signal selectRequested
    signal contextRequested(real x, real y)
    property int _mods: Qt.NoModifier
    function openMenu(x, y) { ctx.requested(x, y); }

    anchors.fill: parent
    anchors.margins: -reach
    radius: Style.cornerRadiusL
    color: playing ? Style.primaryContainer : "transparent"
    onClicked: {
        if (ctx.consumeClick()) return;
        if (selectable && (_mods & Qt.ControlModifier)) selectRequested(); else activated();
    }
    Keys.onMenuPressed: openMenu(width / 2, width / 2)
    Shortcut { sequence: "Shift+F10"; enabled: root.activeFocus; onActivated: root.openMenu(root.width / 2, root.width / 2) }
    TapHandler { acceptedButtons: Qt.LeftButton; onPressedChanged: if (pressed) root._mods = point.modifiers }
    StateLayer {
        anchors.margins: feedback.inset
        control: root
        hovered: root.lit
        stateColor: root.playing || root.onAccent ? Style.onPrimaryContainer : Style.onSurface
    }
    DPressFeedback { id: feedback; control: root }
    FocusRing { visible: root.visualFocus; radius: root.radius + Style.focusRingOffset }
    ContextTap {
        id: ctx
        onRequested: (x, y) => {
            root.contextRequested(x, y);
            if (root.menuKind !== "")
                Ui.contextMenu(root.menuKind, root.menuOid, root, x, y, root.menuHint);
        }
    }
}
