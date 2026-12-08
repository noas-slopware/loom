import QtQuick
import QtQuick.Controls as Controls
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Sort by" dropdown of the Live Radio browser (SV-55): Popular stations sort by Popularity or Name, Local stations by
// Popularity, Name or Frequency, plus an ascending / descending toggle. The choice is remembered (Roon's settings
// radio_browse_popular_sort / _flip and radio_browse_local_sort / _flip). `apply(rows)` sorts a list of station rows;
// bind to `signature` so the list is sorted again when the choice changes.
Controls.ToolButton {
    id: root
    property string mode: "popular"          // "popular" or "local"
    readonly property bool local: mode === "local"
    readonly property var options: local ? [["popularity", "Popularity"], ["name", "Name"], ["frequency", "Frequency"]]
                                         : [["popularity", "Popularity"], ["name", "Name"]]
    readonly property string sort: local ? prefs.localSort : prefs.popularSort
    readonly property bool flip: local ? prefs.localFlip : prefs.popularFlip
    readonly property string signature: sort + (flip ? "-" : "+")
    readonly property string sortLabel: {
        const o = options.find(x => x[0] === sort);
        return o ? o[1] : "Popularity";
    }

    Settings {
        id: prefs
        category: "liveradio"
        property string popularSort: "popularity"
        property bool popularFlip: false
        property string localSort: "popularity"
        property bool localFlip: false
    }

    function choose(id) { if (local) prefs.localSort = id; else prefs.popularSort = id; }
    function setFlip(on) { if (local) prefs.localFlip = on; else prefs.popularFlip = on; }
    function apply(rows) {
        const xs = (rows || []).slice();
        if (sort === "name")
            xs.sort((a, b) => String(a.title || "").localeCompare(String(b.title || "")));
        else if (sort === "frequency")
            xs.sort((a, b) => (parseFloat(a.detail) || 0) - (parseFloat(b.detail) || 0));
        if (flip)
            xs.reverse();
        return xs;
    }

    icon.name: flip ? "view-sort-descending" : "view-sort-ascending"
    text: "Sort by: " + sortLabel
    display: (Router.window && Router.window.compact) ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
    onClicked: menu.popup(root, 0, root.height)
    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
    Controls.ToolTip.text: "Sort by"
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay

    SheetMenu {
        id: menu
        title: "Sort by"
        Controls.MenuItem {
            text: "Popularity"
            icon.name: root.sort === "popularity" ? "checkmark" : ""
            onTriggered: root.choose("popularity")
        }
        Controls.MenuItem {
            text: "Name"
            icon.name: root.sort === "name" ? "checkmark" : ""
            onTriggered: root.choose("name")
        }
        Controls.MenuItem {
            visible: root.local
            height: visible ? implicitHeight : 0
            text: "Frequency"
            icon.name: root.sort === "frequency" ? "checkmark" : ""
            onTriggered: root.choose("frequency")
        }
        Controls.MenuSeparator {}
        Controls.MenuItem {
            text: "Ascending"
            icon.name: !root.flip ? "checkmark" : ""
            onTriggered: root.setFlip(false)
        }
        Controls.MenuItem {
            text: "Descending"
            icon.name: root.flip ? "checkmark" : ""
            onTriggered: root.setFlip(true)
        }
    }
}
