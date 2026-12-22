import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The ⋯ menu on desktop: a Controls.Menu popping up under its ⋯ button, with a header item
// (cover, name, heart), Roon's quick actions, then the entries for that kind of thing.
Controls.Menu {
    id: menu
    property var t: ({})
    property var menuData: ({})     // trackMenu.menu: { header, quick, entries }, empty until loomd answers
    property bool ready: false
    property string kind: "track"
    property var entries: []        // Roon's entries (then the app's own after a separator), see ContextMenuSheet.normalize
    signal entryTriggered(var entry)
    signal quickChosen(string id)
    signal heartClicked

    width: Kirigami.Units.gridUnit * 22
    // Keep it on screen; the menu scrolls when the window is shorter than it.
    height: Math.min(implicitHeight, (Controls.Overlay.overlay ? Controls.Overlay.overlay.height : 800) - Kirigami.Units.largeSpacing * 2)
    margins: Kirigami.Units.smallSpacing

    function showAt(anchor) {
        if (anchor) {
            popup(anchor, anchor.width - width, anchor.height + Kirigami.Units.smallSpacing);
        } else {
            const o = Controls.Overlay.overlay;
            popup(o, Math.round((o.width - width) / 2), Kirigami.Units.gridUnit * 3);
        }
    }

    // At the pointer: the menu's corner on the point, moved back inside the window when it would run out.
    function showAtPoint(item, px, py) {
        const o = Controls.Overlay.overlay;
        if (!item || !o) {
            showAt(null);
            return;
        }
        const p = item.mapToItem(o, px, py);
        const x = Math.max(Kirigami.Units.smallSpacing, Math.min(o.width - width - Kirigami.Units.smallSpacing, p.x));
        const y = Math.max(Kirigami.Units.smallSpacing, Math.min(o.height - height - Kirigami.Units.smallSpacing, p.y));
        popup(o, Math.round(x), Math.round(y));
    }

    Item {
        implicitWidth: menu.width
        implicitHeight: header.implicitHeight + Kirigami.Units.largeSpacing * 2
        MenuHeader {
            id: header
            anchors.fill: parent
            anchors.margins: Kirigami.Units.largeSpacing
            header: menu.menuData.header || ({})
            t: menu.t
            kind: menu.kind
            onHeartClicked: { menu.close(); menu.heartClicked(); }
        }
    }
    Item {
        visible: !menu.ready || (menu.menuData.quick || []).length > 0
        height: visible ? implicitHeight : 0
        implicitWidth: menu.width
        implicitHeight: (menu.ready ? quick.implicitHeight : Kirigami.Units.gridUnit * 4) + Kirigami.Units.smallSpacing * 2
        MenuQuickActions {
            id: quick
            visible: menu.ready
            anchors.fill: parent
            anchors.leftMargin: Kirigami.Units.largeSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.bottomMargin: Kirigami.Units.smallSpacing
            quick: menu.menuData.quick || []
            onChosen: id => { menu.close(); menu.quickChosen(id); }
        }
        Controls.BusyIndicator { anchors.centerIn: parent; visible: !menu.ready; running: visible && menu.opened }   // stops before the menu leaves the window, see SheetDialog
    }
    Controls.MenuSeparator {}

    Component {
        id: itemComp
        Controls.MenuItem {
            property var entry: ({})
            text: entry.label || ""
            checkable: !!entry.checkable
            checked: !!entry.checked
            enabled: entry.enabled !== false
            icon.name: entry.icon || ""
            icon.color: Kirigami.Theme.textColor
            onTriggered: menu.entryTriggered(entry)
            Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && !!entry.description)
            Controls.ToolTip.text: entry.description || ""
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay * 2
        }
    }
    Component {
        id: headerComp
        Controls.MenuItem {
            property var entry: ({})
            text: entry.header || ""
            enabled: false
            font.weight: Font.DemiBold
        }
    }
    Component { id: ruleComp; Controls.MenuSeparator {} }

    // Entries change while the menu is open (the Core fills the details in after it shows).
    Instantiator {
        active: menu.visible
        model: menu.entries
        delegate: QtObject {
            id: slot
            required property var modelData
            property Item item: slot.modelData.separator ? ruleComp.createObject(null) : slot.modelData.header ? headerComp.createObject(null, { entry: slot.modelData }) : itemComp.createObject(null, { entry: slot.modelData })
            Component.onDestruction: if (item) item.destroy()
        }
        onObjectAdded: (index, object) => menu.insertItem(menu.count, object.item)
        onObjectRemoved: (index, object) => { if (object.item) menu.removeItem(object.item); }
    }
}
