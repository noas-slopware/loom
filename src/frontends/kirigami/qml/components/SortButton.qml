import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's sort dropdown ("By date added"): a SORT BY menu with the page's options in Roon's order
// (Roon.sortOptions(page)); the current one is checked and shows its direction. Picking it again
// flips the direction, a new one starts in its own; with Random a dice button reshuffles.
// Remembered per page by Roon.chooseSort (Roon.sorts). Hidden when the page has no options.
RowLayout {
    id: root
    property string page
    readonly property var options: Roon.sorts, Roon.sortOptions(page)
    readonly property var current: Roon.sorts[page] || ({})
    readonly property var selected: options.find(o => o.key === current.key) || options[0] || ({})
    function openMenu() { menu.popup(btn, 0, btn.height); }

    spacing: Kirigami.Units.smallSpacing
    visible: options.length > 0

    Controls.ToolButton {
        id: btn
        text: root.selected.button || root.selected.text || ""
        icon.name: root.selected.dir ? (root.current.asc ? "view-sort-ascending" : "view-sort-descending") : "view-sort"
        display: Controls.AbstractButton.TextBesideIcon
        down: menu.visible
        Accessible.role: Accessible.ButtonMenu
        onClicked: root.openMenu()
    }
    Controls.ToolButton {
        visible: root.selected.key === "random"
        icon.name: "roll"
        text: "Randomize"
        display: Controls.AbstractButton.IconOnly
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: "Shuffle again"
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: Roon.chooseSort(root.page, "random")
    }

    Controls.Menu {
        id: menu
        Controls.MenuItem {
            text: "Sort by"
            enabled: false
        }
        Controls.MenuSeparator {}
        Repeater {
            model: root.options
            delegate: Controls.MenuItem {
                required property var modelData
                readonly property bool isCurrent: modelData.key === root.selected.key
                text: modelData.text
                checkable: true
                checked: isCurrent
                icon.name: isCurrent && modelData.dir ? (root.current.asc ? "view-sort-ascending" : "view-sort-descending") : ""
                onTriggered: Roon.chooseSort(root.page, modelData.key)
            }
        }
    }
}
