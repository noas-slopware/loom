import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Mastodon and Bluesky, in this order on every share surface: buttons side by side, or rows for a phone's bottom sheet.
// The user of it decides what the post says (Router.postLink, Router.postCard).
GridLayout {
    id: root
    property bool rows: false
    signal chosen(string service)

    columns: rows ? 1 : 2
    rowSpacing: 0
    columnSpacing: Kirigami.Units.smallSpacing
    uniformCellWidths: !rows

    readonly property var sites: [{ id: "mastodon", name: "Mastodon" }, { id: "bluesky", name: "Bluesky" }]
    Repeater {
        model: root.rows ? [] : root.sites
        delegate: Controls.Button {
            required property var modelData
            Layout.fillWidth: true
            text: modelData.name
            icon.name: "loom-" + modelData.id + "-symbolic"
            Accessible.name: "Share on " + modelData.name
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: "Share on " + modelData.name
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.chosen(modelData.id)
        }
    }
    Repeater {
        model: root.rows ? root.sites : []
        delegate: Controls.ItemDelegate {
            required property var modelData
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(implicitHeight, Kirigami.Units.gridUnit * 2.75)
            text: modelData.name
            icon.name: "loom-" + modelData.id + "-symbolic"
            Accessible.name: "Share on " + modelData.name
            onClicked: root.chosen(modelData.id)
        }
    }
}
