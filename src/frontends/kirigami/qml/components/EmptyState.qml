import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// An empty page or section, in Roon's own words ("You have no tags", "No playlists in this
// folder yet."): Kirigami.PlaceholderMessage with an icon, the line, an optional hint and an
// optional action button (only where Roon has one). Put it in a page with anchors.centerIn,
// or in a layout with Layout.fillWidth.
Kirigami.PlaceholderMessage {
    id: root
    property string iconName: "data-information"
    property string hint
    property string actionText
    property string actionIcon
    signal action

    icon.name: iconName
    explanation: hint
    helpfulAction: actionText !== "" ? act : null

    readonly property Kirigami.Action act: Kirigami.Action {
        text: root.actionText
        icon.name: root.actionIcon
        onTriggered: root.action()
    }
}
