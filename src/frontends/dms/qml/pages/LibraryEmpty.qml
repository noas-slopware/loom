import QtQuick
import Loom
import qs.DCommon.Common

// Roon's empty browser blocks (library.storage_offline and the empty-library card): with nothing to show and a
// storage location offline, "It looks like one of your Storage locations could be offline. Go to Storage settings
// and make sure everything is connected." with a "Storage" link; with an empty library and nothing narrowing it,
// "You don't have any <noun> in your library" and "Add Music" (Settings > Storage, where folders are added).
Column {
    id: root
    property string noun: "albums"
    property bool empty: false        // the page has no rows
    property bool narrowed: false     // a filter or Focus is on
    readonly property bool offline: (Roon.storage.locations || []).some(l => l.isEnabled && !l.isOnline)
    visible: empty
    spacing: Style.spacingS
    function go() { const w = Window.window; if (w && w.navigate) w.navigate("settings", { tab: "storage" }); }
    LineText {
        visible: root.offline
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        text: "It looks like one of your Storage locations could be offline. Go to Storage settings and make sure everything is connected."
        color: Style.onSurfaceVariant
    }
    LoomButton { visible: root.offline && Roon.features.coreAdmin; variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "storage"; text: "Storage"; onClicked: root.go() }
    LineText {
        visible: !root.offline && !root.narrowed
        text: "You don't have any " + root.noun + " in your library"
        font.pixelSize: Style.fontSizeXLarge
    }
    LoomButton { visible: !root.offline && !root.narrowed && Roon.features.coreAdmin; variant: "tonal"; iconName: "add"; text: "Add Music"; onClicked: root.go() }
}
