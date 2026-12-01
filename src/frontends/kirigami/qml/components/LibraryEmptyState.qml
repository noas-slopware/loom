import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// What a library browser shows when it has no rows (Roon's shared empty-state block, componentlibrary.broo:35091-35118, and
// the offline card of LB-38 / LB-62):
//  - narrowed by a filter, the heart or Focus values: `No albums match "text"` and the hint for what narrows it;
//  - no rows and a storage location is offline: "It looks like one of your Storage locations could be offline. Go to
//    Storage settings and make sure everything is connected." with a "Storage" link;
//  - an empty library: "You don't have any albums in your library" with "Add Music".
// Put it in a page with anchors.centerIn.
Kirigami.PlaceholderMessage {
    id: root
    property string noun: "albums"
    property bool narrowed: false
    property string narrowedTitle: ""
    property string narrowedHint: ""
    property string emptyText: ""          // overrides "You don't have any <noun> in your library"
    property string iconName: "data-information"
    property string actionText: ""         // a page's own button instead of "Add Music" (Composers: "Show all composers")
    signal action
    readonly property var storageNow: Roon.storage
    readonly property bool offline: !!storageNow && !!storageNow.locations && storageNow.locations.some(l => !!l.isEnabled && !l.isOnline)

    icon.name: narrowed ? "view-filter" : iconName
    text: narrowed ? narrowedTitle
        : offline ? "It looks like one of your Storage locations could be offline. Go to Storage settings and make sure everything is connected."
        : emptyText !== "" ? emptyText : "You don't have any " + noun + " in your library"
    explanation: narrowed ? narrowedHint : ""
    helpfulAction: narrowed ? null : actionText !== "" ? ownAction : offline ? storageAction : addAction

    readonly property Kirigami.Action ownAction: Kirigami.Action { text: root.actionText; onTriggered: root.action() }
    readonly property Kirigami.Action storageAction: Kirigami.Action {
        text: "Storage"
        icon.name: "drive-harddisk"
        onTriggered: Router.window.openSettingsTarget("settings/storage")
    }
    // Roon's "Add Music" dialog is the Storage settings' folder picker.
    readonly property Kirigami.Action addAction: Kirigami.Action {
        text: "Add Music"
        icon.name: "list-add"
        onTriggered: Router.window.openSettingsTarget("settings/storage")
    }
}
