import QtQuick
import QtQuick.Controls.Basic
import Loom

// M3 Expressive vertical menu: surfaceContainerLow container, corner L (16),
// items with corner XS (4) and M (12) on the first/last, 4 px inset.
// Item fields: text, icon, action, separator, keepOpen; header (a group label such as Roon's
// "SORT BY", not clickable); checked (M3E selected item: tertiary container, full
// corners) with trailingIcon (e.g. the sort direction arrow); enabled: false (38%);
// toggle (a switch item: shows `checked` on DToggle, stays open).
Popup {
    id: root

    // Compact windows (under 600 dp): a bottom sheet over a scrim instead of a popover at its button.
    readonly property bool sheet: Ui.compact && !!Overlay.overlay
    function placeSheet() {
        if (!sheet || !parent) return;
        const o = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = parent.mapFromItem(Overlay.overlay, 0, 0).x;
        y = o.y;
    }
    modal: sheet
    dim: sheet
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onHeightChanged: if (visible) placeSheet()
    property var items: []   // [{ text, icon, action, separator, keepOpen, header, checked, trailingIcon, enabled, toggle }]
    // Menus with any icon keep an icon column on every item, so the labels line up.
    readonly property bool anyIcon: (items || []).some(i => !!i && !!i.icon)
    signal triggered(string action)

    padding: Ui.spacingXS
    focus: true
    onOpened: {
        for (let i = 0; i < rep.count; i++) { const r = rep.itemAt(i); if (r && r.clickable) { r.forceActiveFocus(); break; } }
    }
    onAboutToShow: {
        Qt.callLater(placeSheet);
        const w = root.contentItem ? root.contentItem.Window.window : null; if (w && w.popupOpened) w.popupOpened(root);
    }
    onClosed: { const w = root.contentItem ? root.contentItem.Window.window : null; if (w && w.popupClosed) w.popupClosed(root); }
    // Stay inside the window; the phone sheet is the window's full width, so it has none (with them Qt pushed the
    // full-width sheet 8 px right, past the window's edge).
    margins: sheet ? 0 : Ui.spacingS
    implicitWidth: Math.max(200, column.implicitWidth + padding * 2)
    width: sheet ? Overlay.overlay.width : implicitWidth
    background: Rectangle {
        color: Theme.surfaceContainerLow
        radius: Theme.radius("l")
        border.width: 1
        border.color: Theme.withAlpha(Theme.outlineVariant, 0.5)
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects }
    }

    // A menu taller than the window (a box set's discs) scrolls inside it instead of running off the edge.
    readonly property real maxContentHeight: (Overlay.overlay ? Overlay.overlay.height : 600) - (sheet ? 0 : margins * 2) - padding * 2
    function ensureVisible(item) {
        const y = item.mapToItem(column, 0, 0).y;
        if (y < flick.contentY)
            flick.contentY = y;
        else if (y + item.height > flick.contentY + flick.height)
            flick.contentY = y + item.height - flick.height;
    }

    contentItem: Flickable {
        id: flick
        implicitWidth: column.implicitWidth
        implicitHeight: Math.min(column.implicitHeight, root.maxContentHeight)
        contentWidth: column.width
        contentHeight: column.implicitHeight
        clip: interactive
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: flick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
    Column {
        id: column
        width: flick.width   // the rows fill the menu, as when the Column was the popup's content item
        spacing: 2
    // A popup swallows Tab, so it walks its own focus chain (the chain stops at the popup's edge).
    Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
    Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }

        Repeater {
            id: rep
            model: root.items
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool first: index === 0
                readonly property bool last: index === rep.count - 1
                readonly property bool isHeader: !!modelData.header
                readonly property bool isToggle: !!modelData.toggle
                readonly property bool isChecked: !!modelData.checked && !isToggle
                readonly property bool isEnabled: modelData.enabled !== false
                readonly property bool clickable: !modelData.separator && !isHeader && isEnabled
                width: Math.max(column.width, rowContent.implicitWidth + Ui.spacingL * 2 + (trailing.visible ? trailing.width + Ui.spacingM : 0) + (isToggle ? switchItem.width + Ui.spacingL : 0))
                height: modelData.separator ? 9 : isHeader ? 32 : 44
                // Keyboard: Tab / Shift+Tab (or the arrows) move through the entries, Enter or Space picks one.
                activeFocusOnTab: clickable
                onActiveFocusChanged: if (activeFocus) root.ensureVisible(row)
                function pick() {
                    if (!row.modelData.keepOpen && !row.isToggle) root.close();
                    root.triggered(row.modelData.action || "");
                }
                Keys.onPressed: ev => {
                    if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { row.pick(); ev.accepted = true; }
                    else if (ev.key === Qt.Key_Down) { row.nextItemInFocusChain(true).forceActiveFocus(); ev.accepted = true; }
                    else if (ev.key === Qt.Key_Up) { row.nextItemInFocusChain(false).forceActiveFocus(); ev.accepted = true; }
                }
                color: isChecked ? Theme.tertiaryContainer : "transparent"
                topLeftRadius: isChecked ? height / 2 : first ? Theme.radius("m") : Theme.radius("xs")
                topRightRadius: topLeftRadius
                bottomLeftRadius: isChecked ? height / 2 : last ? Theme.radius("m") : Theme.radius("xs")
                bottomRightRadius: bottomLeftRadius
                Rectangle {
                    visible: !!row.modelData.separator
                    anchors.centerIn: parent
                    width: parent.width - Ui.spacingS * 2
                    height: 1
                    color: Theme.outlineVariant
                }
                Row {
                    id: rowContent
                    visible: !row.modelData.separator
                    opacity: row.isEnabled ? 1 : 0.38
                    anchors.verticalCenter: parent.verticalCenter
                    x: Ui.spacingM
                    spacing: Ui.spacingM
                    DIcon {
                        visible: root.anyIcon && !row.isHeader
                        name: row.modelData.icon || ""
                        size: Ui.iconSizeMedium
                        color: row.isChecked ? Theme.onTertiaryContainer : Theme.onSurfaceVariant
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    StyledText {
                        text: row.modelData.text || ""
                        anchors.verticalCenter: parent.verticalCenter
                        font.pixelSize: row.isHeader ? Ui.fontSizeSmall : Ui.fontSizeMedium
                        font.weight: row.isHeader || row.isChecked ? Ui.fontWeightMedium : Theme.fontWeight
                        color: row.isHeader ? Theme.onSurfaceVariant : row.isChecked ? Theme.onTertiaryContainer : Theme.onSurface
                    }
                }
                DToggle {
                    id: switchItem
                    visible: row.isToggle && !row.modelData.separator
                    anchors.right: parent.right
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    checked: !!row.modelData.checked
                    enabled: false   // the whole row is the target
                }
                DIcon {
                    id: trailing
                    visible: !!row.modelData.trailingIcon && !row.modelData.separator && !row.isToggle
                    name: row.modelData.trailingIcon || ""
                    size: Ui.iconSizeMedium
                    color: row.isChecked ? Theme.onTertiaryContainer : Theme.onSurfaceVariant
                    anchors.right: parent.right
                    anchors.rightMargin: Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                }
                Rectangle {
                    // state layer with the item's own corners
                    anchors.fill: parent
                    visible: row.clickable
                    topLeftRadius: parent.topLeftRadius
                    topRightRadius: parent.topRightRadius
                    bottomLeftRadius: parent.bottomLeftRadius
                    bottomRightRadius: parent.bottomRightRadius
                    color: Theme.onSurface
                    opacity: itemMouse.pressed ? Ui.pressOpacity : row.activeFocus ? Ui.focusOpacity : itemMouse.containsMouse ? Ui.hoverOpacity : 0
                    Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
                }
                MouseArea {
                    id: itemMouse
                    anchors.fill: parent
                    enabled: row.clickable
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (!row.modelData.keepOpen && !row.isToggle)
                            root.close();
                        root.triggered(row.modelData.action || "");
                    }
                }
            }
        }
    }
    }
}
