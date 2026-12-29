import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's sort dropdown ("By date added ▾"): a SORT BY menu with the page's options in Roon's
// order; the selected one is in the accent colour with an arrow for its direction. Picking it
// again flips the direction, picking Random reshuffles. Remembered per page (Roon.sorts).
Row {
    id: root
    property string page
    readonly property var options: Roon.sortOptions(page)
    readonly property var current: Roon.sorts[page] || ({})
    readonly property var selected: options.find(o => o.key === current.key) || options[0] || ({})
    spacing: Style.spacingXS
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
    onRandomTipChanged: if (randomTip) { tipPop.get().open(); tips.randomSortAlbums = true; }
    Lazy {
        id: tipPop
        LoomPopup {
            id: tipPop
            sheet: false
            y: -height - Style.spacingS
            width: 260
            padding: Style.spacingM
            closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
            Timer { interval: 9000; running: tipPop.opened; onTriggered: tipPop.close() }
            contentItem: Column {
                spacing: 2
                LineText { text: "New random sort"; font.weight: Style.fontWeightBold }
                LineText { width: 236; text: "Your collection, reshuffled every time!"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
        }
    }

    LoomButton {
        id: btn
        variant: "tonal"
        text: root.selected.button || ""
        iconName: "arrow_drop_down"
        iconTrailing: true
        buttonHeight: Style.buttonHeightXS
        onClicked: {
            // Below the button, right-aligned inside the window.
            const win = btn.Window.window ? btn.Window.window.contentItem : root.parent;
            const p = btn.mapToItem(win, 0, btn.height + Style.spacingXS);
            menu.parent = win;
            menu.x = Math.max(Style.spacingS, Math.min(p.x, win.width - menu.width - Style.spacingS));
            menu.y = p.y;
            menu.open();
        }
    }
    LoomIconButton {
        visible: root.selected.key === "random"
        iconName: "casino"
        variant: "tonal"
        buttonSize: Style.buttonHeightXS
        iconSize: Style.iconSizeSmall
        tooltipText: "Randomize again"
        onClicked: Roon.chooseSort(root.page, "random")
    }

    ActionMenu {
        id: menu
        items: [{ header: true, text: "SORT BY" }].concat(root.options.map(o => ({
            text: o.text, action: o.key, checked: o.key === root.selected.key,
            trailingIcon: o.key === root.selected.key && o.dir ? (root.current.asc ? "arrow_upward" : "arrow_downward") : ""
        })))
        onTriggered: key => Roon.chooseSort(root.page, key)
    }
    // Screenshot hook (--screenshot <page>sort): open the menu.
    function openMenu() { btn.clicked(); }
}
