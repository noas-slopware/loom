import QtQuick
import QtQuick.Controls.Basic
import QtCore
import Loom

// Roon's sort dropdown ("By date added ▾"): a SORT BY menu with the page's options in Roon's
// order; the selected one is in the accent colour with an arrow for its direction. Picking it
// again flips the direction, picking Random reshuffles. Remembered per page (Roon.sorts).
Row {
    id: root
    property string page
    readonly property var options: Roon.sortOptions(page)
    readonly property var current: Roon.sorts[page] || ({})
    readonly property var selected: options.find(o => o.key === current.key) || options[0] || ({})
    spacing: Ui.spacingXS
    // Roon's once-only tip when My Albums first sorts by Random (popup_random_sort_albums_tip, registry
    // random_sort_launch_tooltip_albums): "New random sort" / "Your collection, reshuffled every time!".
    Settings { id: tips; category: "tips"; property bool randomSortAlbums: false }
    // Settings reads the stored value when the component completes; before that randomSortAlbums is its default (false), so
    // the tip waits for completion or it would open on every visit.
    property bool settingsLoaded: false
    Component.onCompleted: settingsLoaded = true
    readonly property bool randomTip: settingsLoaded && page === "albums" && selected.key === "random" && !tips.randomSortAlbums
    // Seen as soon as it shows (Roon's key is set when the tip opens): leaving the page while it is open, which closes
    // it without onClosed, must not bring it back on the next visit.
    onRandomTipChanged: if (randomTip) { tipPop.open(); tips.randomSortAlbums = true; }
    Popup {
        id: tipPop
        y: -height - Ui.spacingS
        width: 260
        padding: Ui.spacingM
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        Timer { interval: 9000; running: tipPop.opened; onTriggered: tipPop.close() }
        background: Rectangle { color: Theme.primary; radius: Theme.radius("m") }
        contentItem: Column {
            spacing: 2
            StyledText { text: "New random sort"; font.weight: Ui.fontWeightBold; color: Theme.onPrimary }
            StyledText { width: 236; text: "Your collection, reshuffled every time!"; color: Theme.onPrimary; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
    }

    DButton {
        id: btn
        variant: "tonal"
        text: root.selected.button || ""
        iconName: "arrow_drop_down"
        iconTrailing: true
        buttonHeight: Ui.buttonHeightXS
        onClicked: {
            // Below the button, right-aligned inside the window.
            const win = btn.Window.window ? btn.Window.window.contentItem : root.parent;
            const p = btn.mapToItem(win, 0, btn.height + Ui.spacingXS);
            menu.parent = win;
            menu.x = Math.max(Ui.spacingS, Math.min(p.x, win.width - menu.width - Ui.spacingS));
            menu.y = p.y;
            menu.open();
        }
    }
    DIconButton {
        visible: root.selected.key === "random"
        icon: "casino"
        variant: "tonal"
        buttonSize: Ui.buttonHeightXS
        iconSize: Ui.iconSizeSmall
        tooltip: "Randomize again"
        onClicked: Roon.chooseSort(root.page, "random")
    }

    Popup {
        id: menu
        focus: true
        padding: Ui.spacingXS
        implicitWidth: Math.max(220, column.implicitWidth + padding * 2)
        background: Rectangle {
            color: Theme.surfaceContainerLow
            radius: Theme.radius("l")
            border.width: 1
            border.color: Theme.withAlpha(Theme.outlineVariant, 0.5)
        }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
        }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects } }

        contentItem: Column {
            Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
            id: column
            spacing: 2
            StyledText {
                text: "SORT BY"
                leftPadding: Ui.spacingM
                topPadding: Ui.spacingS
                bottomPadding: Ui.spacingXS
                font.pixelSize: Ui.fontSizeSmall
                font.weight: Ui.fontWeightBold
                font.letterSpacing: 0.8
                color: Theme.onSurfaceVariant
            }
            Repeater {
                id: rep
                model: root.options
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool isSelected: modelData.key === root.selected.key
                    width: Math.max(column.width, rowContent.implicitWidth + Ui.spacingM * 2)
                    height: 40
                    topLeftRadius: index === 0 ? Theme.radius("m") : Theme.radius("xs")
                    topRightRadius: topLeftRadius
                    bottomLeftRadius: index === rep.count - 1 ? Theme.radius("m") : Theme.radius("xs")
                    bottomRightRadius: bottomLeftRadius
                    color: isSelected ? Theme.secondaryContainer : "transparent"
                    Row {
                        id: rowContent
                        x: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Ui.spacingS
                        StyledText {
                            text: row.modelData.text
                            anchors.verticalCenter: parent.verticalCenter
                            color: row.isSelected ? Theme.primary : Theme.onSurface
                            font.weight: row.isSelected ? Ui.fontWeightBold : Theme.fontWeight
                        }
                        DIcon {
                            visible: row.isSelected && row.modelData.dir
                            name: root.current.asc ? "arrow_upward" : "arrow_downward"
                            size: Ui.iconSizeSmall
                            color: Theme.primary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    Rectangle {
                        anchors.fill: parent
                        topLeftRadius: parent.topLeftRadius
                        topRightRadius: parent.topRightRadius
                        bottomLeftRadius: parent.bottomLeftRadius
                        bottomRightRadius: parent.bottomRightRadius
                        color: Theme.onSurface
                        opacity: itemMouse.pressed ? Ui.pressOpacity : itemMouse.containsMouse ? Ui.hoverOpacity : 0
                    }
                    MouseArea {
                        id: itemMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            menu.close();
                            Roon.chooseSort(root.page, row.modelData.key);
                        }
                    }
                }
            }
        }
    }
    // Screenshot hook (--screenshot <page>sort): open the menu.
    function openMenu() { btn.clicked(); }
}
