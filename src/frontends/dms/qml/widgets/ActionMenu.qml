import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// A menu filled from a list, which is how Loom's pages describe their menus.
// items: [{ text, icon, action, enabled, danger, checked, trailingIcon, keepOpen, toggle, separator, header }]
// - header: a group label such as Roon's "SORT BY", not clickable
// - checked: the current pick (a check mark), or with trailingIcon the arrow for its direction
// - toggle: on or off, shown by the check mark; the menu stays open
LoomMenu {
    id: root
    property var items: []
    signal triggered(string action)

    // A menu with any icon keeps an icon column on every row, so the labels line up.
    readonly property bool anyIcon: (items || []).some(i => !!i && !!i.icon)

    Repeater {
        // By count: a row stays alive when its entry changes, so a menu that stays open keeps its highlight.
        model: (root.items || []).length
        delegate: Loader {
            id: slot
            required property int index
            readonly property var entry: (root.items || [])[index] || ({})
            width: parent ? parent.width : 0
            sourceComponent: entry.separator ? divider : entry.header ? heading : row
        }
    }
    readonly property Component divider: DMenuDivider {}
    readonly property Component heading: Item {
        readonly property var entry: parent && parent.entry || ({})
        implicitHeight: Style.menuItemHeight - Style.spacingXS
        LineText {
            x: Style.spacingM
            width: parent.width - Style.spacingM * 2
            anchors.verticalCenter: parent.verticalCenter
            text: parent.entry.text || ""
            font.pixelSize: Style.fontSizeSmall
            font.weight: Style.fontWeightMedium
            color: Style.onSurfaceVariant
            Accessible.role: Accessible.Heading
        }
    }
    readonly property Component row: DMenuItem {
        readonly property var modelData: parent && parent.entry || ({})
        text: modelData.text || ""
        iconName: modelData.icon || (root.anyIcon ? " " : "")
        trailingIconName: modelData.trailingIcon || ""
        checked: !!modelData.checked
        danger: !!modelData.danger
        enabled: modelData.enabled !== false
        Accessible.role: Accessible.MenuItem
        function pick() { click(); }   // the --press test hook
        onClicked: {
            const action = modelData.action || "";
            if (!modelData.keepOpen && !modelData.toggle)
                root.close();
            root.triggered(action);
        }
    }
}
