import QtQuick
import Loom

// DMS DButton: pill at rest; pressed corner by height (S 8, M 12, L 16, per Shape.js
// buttonCorner and M3E). filled / tonal / text / outlined.
Rectangle {
    id: root
    property string text
    property string iconName
    property string iconSource   // an SVG glyph of our own (SymbolicIcon) in the icon's place
    property string accessibleName
    property bool iconTrailing: false
    property string variant: "filled"
    property real buttonHeight: Ui.buttonHeightS
    property bool roundLeft: true
    property bool roundRight: true
    // Disabled (M3): content onSurface at 38%, filled/tonal containers onSurface at 12%.
    // On a page with colours of its own (Year On Record): the container and what is on it.
    property color fill: variant === "filled" ? Theme.primary : variant === "tonal" ? Theme.secondaryContainer : "transparent"
    property color ink: variant === "filled" ? Theme.onPrimary : variant === "tonal" ? Theme.onSecondaryContainer : Theme.primary
    readonly property color contentColor: !enabled ? Theme.withAlpha(Theme.onSurface, 0.38) : ink
    // Layout helpers for tight rows: a fixed label width (values that change, like a volume,
    // keep the button still), a cap with the label elided, or the icon alone.
    property real labelWidth: 0
    property real maximumWidth: -1
    property bool showLabel: true
    property string tooltip
    readonly property bool iconOnly: (iconName !== "" || iconSource !== "") && (!showLabel || text === "")
    readonly property real padding: buttonHeight <= Ui.buttonHeightXS ? Ui.spacingM : buttonHeight <= Ui.buttonHeightS ? Ui.spacingL : Ui.spacingXL
    readonly property real iconPart: iconName !== "" || iconSource !== "" ? Ui.iconSizeMedium + row.spacing : 0
    signal clicked

    implicitHeight: buttonHeight
    // M3E padding: XS 12, S 16, M 24 (DMS DButton horizontalPadding).
    implicitWidth: iconOnly ? (text === "" && showLabel ? buttonHeight * 1.5 : buttonHeight)
                            : Math.max(58, iconPart + (labelWidth > 0 ? labelWidth : label.implicitWidth) + padding * 2)
    width: maximumWidth >= 0 ? Math.min(implicitWidth, maximumWidth) : implicitWidth
    radius: mouse.pressed ? Theme.buttonRadius(width, height, buttonHeight, true, false) : Theme.fullRadius(width, height)
    color: !enabled && (variant === "filled" || variant === "tonal") ? Theme.withAlpha(Theme.onSurface, 0.12) : fill
    border.width: variant === "outlined" ? 1 : 0
    border.color: Theme.outlineVariant
    Behavior on radius {
        // DMS DButton: pressProgress over expressiveEffects (200 ms) on the standard curve.
        NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveStandard }
    }
    Accessible.role: Accessible.Button
    Accessible.name: accessibleName || text || tooltip
    // Keyboard: Tab reaches it, Enter and Space press it, a ring shows where it is.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (enabled && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.clicked(); ev.accepted = true; } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Ui.spacingS
        layoutDirection: root.iconTrailing ? Qt.RightToLeft : Qt.LeftToRight
        DIcon {
            visible: root.iconName !== ""
            name: root.iconName
            size: Ui.iconSizeMedium
            filled: true
            color: root.contentColor
            anchors.verticalCenter: parent.verticalCenter
        }
        Loader {
            active: root.iconSource !== ""
            visible: active
            anchors.verticalCenter: parent.verticalCenter
            sourceComponent: SymbolicIcon { source: root.iconSource; size: Ui.iconSizeMedium; color: root.contentColor }
        }
        StyledText {
            id: label
            visible: !root.iconOnly
            width: Math.max(0, Math.min(root.labelWidth > 0 ? root.labelWidth : implicitWidth, root.width - root.padding * 2 - root.iconPart))
            horizontalAlignment: root.labelWidth > 0 ? Text.AlignLeft : Text.AlignHCenter
            text: root.text
            color: root.contentColor
            font.weight: Ui.fontWeightMedium
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    StateLayer {
        stateColor: root.contentColor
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
        border.color: Theme.primary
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
    Loader {
        active: root.tooltip !== "" && root.enabled && root.visible && root.opacity > 0 && mouse.containsMouse && !mouse.pressed && !mouse.tipDone
        sourceComponent: Item { DTooltip { target: root; text: root.tooltip } }
    }
}
