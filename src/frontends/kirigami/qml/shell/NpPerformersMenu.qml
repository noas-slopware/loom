import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's queue_performers_menu ("More..." on Now Playing): every performer of the track in a scrolling list. A name
// with a key opens that artist (a link); a name without one is plain text.
SheetDialog {
    id: root
    property var people: []
    title: "Performers"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]

    ColumnLayout {
        spacing: 0
        Repeater {
            model: root.people
            delegate: Controls.ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                enabled: !!modelData.key
                text: modelData.name || ""
                onClicked: { const k = modelData.key; root.close(); Router.go("artist", String(k)); }
                contentItem: Controls.Label {
                    text: parent.text
                    color: parent.enabled ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                    elide: Text.ElideRight
                }
            }
        }
    }
}
