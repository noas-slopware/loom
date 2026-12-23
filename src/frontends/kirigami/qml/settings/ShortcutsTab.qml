import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Keyboard shortcuts" tab (settings_shortcuts_pane, settings.broo:6792): the key, then what it
// does, in Roon's order and words (Ctrl on Linux). Desktop only, like Roon's.
ColumnLayout {
    id: tab
    spacing: 0
    readonly property var rows: [
        ["Tab", "Toggle navigation menu (use numbers to navigate further)"],
        ["Ctrl+E", "Show queue"],
        ["Ctrl+S", "Show Now playing"],
        ["Ctrl+/", "Show MUSE"],
        ["Ctrl+Y", "Show history"],
        ["Ctrl+,", "Show settings"],
        ["Ctrl+I", "Open editor"],
        ["Ctrl+Left", "Go back to previous screen in your navigation history"],
        ["Ctrl+Right", "Go forward to next screen in your navigation history"],
        ["Spacebar", "Play/pause"],
        ["Ctrl+J", "Previous track"],
        ["Ctrl+K", "Next track"],
        ["Ctrl+Up", "Volume up"],
        ["Ctrl+Down", "Volume down"],
        ["Ctrl+M", "Toggle mute"],
        ["Ctrl+B", "Add bookmark"],
        ["Ctrl+F", "Search"],
        ["Ctrl+A", "Select all"],
        ["Ctrl+D", "DeSelect all"],
        ["F11", "Enter fullscreen mode"],
        ["Ctrl+T", "Stop music"],
        ["/ (slash)", "Filter (on music browsers)"],
        ["Ctrl+G", "Toggle focus (on music browsers)"]
    ].filter(r => r[0] === "Ctrl+Y" ? Roon.features.history : r[0] === "Ctrl+B" ? Roon.features.bookmarks : true)
    FormCard.FormHeader { title: "Keyboard shortcuts" }
    FormCard.FormCard {
        Repeater {
            model: tab.rows
            delegate: ColumnLayout {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: row.index > 0 }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    hoverEnabled: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 7
                            text: row.modelData[0]
                            font.family: "monospace"
                            font.weight: Font.DemiBold
                        }
                        Controls.Label { Layout.fillWidth: true; text: row.modelData[1]; wrapMode: Text.Wrap }
                    }
                }
            }
        }
    }
}
