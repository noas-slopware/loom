import QtQuick
import Loom
import qs.DCommon.Common

// Roon's Settings > Keyboard shortcuts (settings_shortcuts_pane): key, then what it does, in Roon's order
// and words. Only the shortcuts this app wires are listed (Ctrl on Linux); the last two are Loom's own.
Column {
    id: root
    spacing: 2
    readonly property var rows: [
        ["Ctrl+E", "Show queue"], ["Ctrl+S", "Show Now playing"], ["Ctrl+Y", "Show history"], ["Ctrl+,", "Show settings"],
        ["Ctrl+I", "Open editor"], ["Ctrl+Left", "Go back to previous screen in your navigation history"],
        ["Ctrl+Right", "Go forward to next screen in your navigation history"], ["Spacebar", "Play/pause"],
        ["Ctrl+J", "Previous track"], ["Ctrl+K", "Next track"], ["Ctrl+Up", "Volume up"], ["Ctrl+Down", "Volume down"],
        ["Ctrl+M", "Toggle mute"], ["Ctrl+B", "Add bookmark"], ["Ctrl+F", "Search"], ["Ctrl+A", "Select all"],
        ["Ctrl+D", "DeSelect all"], ["F11", "Enter fullscreen mode"], ["Ctrl+T", "Stop music"],
        ["/ (slash)", "Filter (on music browsers)"], ["Ctrl+G", "Toggle focus (on music browsers)"],
        ["Ctrl+\\", "Show or hide the sidebar"], ["F1", "Keyboard shortcuts"]
    ].filter(r => r[0] === "Ctrl+Y" ? Roon.features.history : r[0] === "Ctrl+B" ? Roon.features.bookmarks : r[0] === "Ctrl+I" ? Roon.features.metadataEdit : true)
    LineText { width: parent.width; topPadding: Style.spacingL; bottomPadding: Style.spacingS; text: "Keyboard shortcuts"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium; color: Style.primary }
    Repeater {
        model: root.rows
        delegate: ListRow {
            required property var modelData
            required property int index
            width: root.width
            height: Math.max(52, desc.implicitHeight + Style.spacingM * 2)
            interactive: false
            first: index === 0
            last: index === root.rows.length - 1
            Rectangle {
                id: key
                width: Math.min(150, Math.max(96, keyText.implicitWidth + Style.spacingM * 2))
                height: 28
                anchors.verticalCenter: parent.verticalCenter
                radius: Style.cornerRadiusXS
                color: Style.chipSurfaceNested
                LineText { id: keyText; anchors.centerIn: parent; text: modelData[0]; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium }
            }
            LineText { id: desc; anchors.left: key.right; anchors.leftMargin: Style.spacingL; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
    }
}
