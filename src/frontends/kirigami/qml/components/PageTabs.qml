import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// In-page tabs (Roon's TRACKS | CREDITS | VERSIONS, OVERVIEW | DISCOGRAPHY | ...): the native
// Controls.TabBar (Breeze tabs), each tab as wide as its label, start-aligned. When the tabs are
// wider than the page (a phone) the bar scrolls sideways instead of cutting a label: TabBar turns
// flickable by itself once its buttons' implicit widths exceed it, and the current tab is kept in view.
// tabs: [{ id, label, icon?, visible? }]; currentId; selected(id) when the user picks one.
Controls.TabBar {
    id: root
    property var tabs: []
    property string currentId: ""
    signal selected(string id)

    readonly property var shownTabs: (tabs || []).filter(t => t.visible !== false)
    // Index 0 is an empty, invisible tab: the style's TabBar measures its first tab while the
    // Repeater hasn't filled in yet, and an empty bar made it read the height of null.
    readonly property int wantedIndex: 1 + Math.max(0, shownTabs.findIndex(t => t.id === currentId))

    position: Controls.TabBar.Header
    // The page owns the current tab: a click only asks (selected), the bar follows currentId.
    function sync() { if (currentIndex !== wantedIndex) currentIndex = wantedIndex; }
    onWantedIndexChanged: sync()
    onCurrentIndexChanged: Qt.callLater(sync)
    Component.onCompleted: sync()

    Controls.TabButton {
        width: 0
        visible: false
        enabled: false
    }
    Repeater {
        model: root.shownTabs
        delegate: Controls.TabButton {
            required property var modelData
            text: (modelData.label || modelData.text || "").replace(/&/g, "&&")   // & would be a mnemonic
            icon.name: modelData.icon || ""
            width: implicitWidth
            onClicked: root.selected(modelData.id)
        }
    }
}
