import QtQuick
import Loom

// DMS DIconButton: standard / filled / tonal, round at rest, squarer when pressed.
// `checked` is the caller's state (usually bound to what the Core says): a click only
// emits clicked(), the caller asks Roon for the change and the binding follows the answer.
// `tooltip` is the accessible name and an M3 plain tooltip on hover.
Rectangle {
    id: root
    property string icon
    property real buttonSize: Ui.buttonHeightS
    property real iconSize: Ui.iconSize
    property string variant: "standard"   // standard, filled, tonal
    property bool checkable: false
    property bool checked: false
    property bool iconFilled: checkable && checked
    property color iconColor: filled ? (variant === "filled" ? Theme.onPrimary : Theme.onSecondaryContainer)
                                     : (checked ? Theme.primary : Theme.onSurfaceVariant)
    property color focusColor: Theme.primary   // the keyboard ring; a page with its own colours sets it
    property string tooltip
    // A round Core picture in place of the icon (the profile button): drawn in the icon's place, the icon's size plus
    // 4 px, inside the same button box as every other icon button; the icon shows until the picture has loaded.
    property string imageKey: ""
    readonly property bool filled: variant === "filled" || variant === "tonal"
    readonly property bool hovered: mouse.containsMouse
    signal clicked

    implicitWidth: buttonSize
    implicitHeight: buttonSize
    radius: mouse.pressed ? Theme.buttonRadius(width, height, buttonSize, true, false) : Theme.fullRadius(width, height)
    // M3 disabled: container onSurface 10 %, content onSurface 38 % (dimmed once, not twice).
    color: !enabled && filled ? Theme.withAlpha(Theme.onSurface, 0.10)
         : variant === "filled" ? Theme.primary : variant === "tonal" ? Theme.secondaryContainer : "transparent"
    Behavior on radius {
        // DMS DButton: pressProgress over expressiveEffects (200 ms) on the standard curve.
        NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveStandard }
    }
    Accessible.role: Accessible.Button
    Accessible.name: tooltip.split("\t")[0] || icon
    // Keyboard: Tab reaches it, Enter and Space press it, a ring shows where it is.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (enabled && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.clicked(); ev.accepted = true; } }

    Accessible.checkable: checkable
    Accessible.checked: checked

    DIcon {
        anchors.centerIn: parent
        visible: !picture.item || !picture.item.ready
        name: root.icon
        size: root.iconSize
        filled: root.iconFilled
        color: root.enabled ? root.iconColor : Theme.withAlpha(Theme.onSurface, 0.38)
    }
    Loader {
        id: picture
        active: root.imageKey !== ""
        visible: !!item && item.ready
        anchors.centerIn: parent
        width: root.iconSize + 4
        height: width
        sourceComponent: CoverArt {
            circle: true
            requestSize: 64
            imageKey: root.imageKey
            placeholderIcon: root.icon
            opacity: root.enabled ? 1 : 0.38
        }
    }
    StateLayer {
        stateColor: root.iconColor
        hovered: mouse.containsMouse
        pressed: mouse.pressed
        focused: root.activeFocus
    }
    Rectangle {
        visible: root.activeFocus
        anchors.fill: parent
        anchors.margins: -3
        radius: root.radius + 3
        color: "transparent"
        border.width: 2
        border.color: root.focusColor
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        // Touch: on compact windows the hit area grows to 44 px each way, the look stays.
        anchors.topMargin: Ui.compact ? Math.min(0, (44 - root.height) / 2) : 0
        anchors.bottomMargin: anchors.topMargin
        anchors.leftMargin: Ui.compact ? Math.min(0, (44 - root.width) / 2) : 0
        anchors.rightMargin: anchors.leftMargin
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        // A click hides the tooltip until the pointer leaves (it would sit over a menu it opened).
        property bool tipDone: false
        onContainsMouseChanged: if (!containsMouse) tipDone = false
        onClicked: { tipDone = true; root.clicked(); }
    }
    // Made only while the pointer rests on the button (these sit in long lists).
    Loader {
        // The pointer first: the other terms are only read (and only re-evaluated on change) while it is over the button.
        active: mouse.containsMouse && !mouse.pressed && !mouse.tipDone && root.tooltip !== "" && root.enabled && root.visible && root.opacity > 0
        sourceComponent: Item { DTooltip { target: root; text: root.tooltip } }
    }
}
