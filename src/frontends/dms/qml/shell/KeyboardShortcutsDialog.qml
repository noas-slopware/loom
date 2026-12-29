import QtQuick
import Loom
import qs.DCommon.Common

// Keyboard shortcuts reference (Roon's Settings > Keyboard shortcuts; Ctrl on Linux). Only the
// shortcuts Loom wires are listed.
LoomDialog {
    id: root
    heading: "Keyboard shortcuts"
    dialogWidth: 520
    readonly property var groups: [
        { title: "Navigation", rows: [
            ["Ctrl+\\", "Show or hide the sidebar"], ["Tab / Shift+Tab", "Move between controls"], ["Ctrl+F", "Search"], ["Ctrl+Left / Ctrl+Right", "Back / forward"],
            ["Ctrl+S", "Now Playing"], ["Ctrl+E", "Queue"], ["Ctrl+Y", "History"], ["Ctrl+B", "Add a bookmark"], ["Ctrl+,", "Settings"], ["F1", "Keyboard shortcuts"], ["F11", "Enter or exit full screen"] ] },
        { title: "Playback", rows: [
            ["Space", "Play or pause (presses the focused control)"], ["Ctrl+J / Ctrl+K", "Previous / next"], ["Ctrl+T", "Stop"],
            ["Ctrl+Up / Ctrl+Down", "Volume up / down"], ["Ctrl+M", "Mute"], ["Ctrl+Shift+M", "Mini player"] ] },
        { title: "Browsing", rows: [
            ["/", "Filter the page"], ["Ctrl+G", "Focus"], ["Ctrl+I", "Editor"], ["Ctrl+A / Ctrl+D", "Select all or none, while selecting"] ] }
    ]
    function wired(r) { return r[0] === "Ctrl+Y" ? Roon.features.history : r[0] === "Ctrl+B" ? Roon.features.bookmarks : r[0] === "Ctrl+I" ? Roon.features.metadataEdit : true; }
    Repeater {
        model: root.groups
        delegate: Column {
            id: grp
            required property var modelData
            width: parent.width
            spacing: Style.spacingXS
            LineText { text: grp.modelData.title; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
            Repeater {
                model: grp.modelData.rows.filter(root.wired)
                delegate: Row {
                    required property var modelData
                    width: parent.width
                    spacing: Style.spacingM
                    Rectangle {
                        id: keyCap
                        width: Math.max(150, keys.implicitWidth + Style.spacingM * 2)
                        height: 28
                        radius: Style.cornerRadiusXS
                        color: Style.chipSurfaceNested
                        LineText { id: keys; anchors.centerIn: parent; text: modelData[0]; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium }
                    }
                    LineText { width: parent.width - keyCap.width - Style.spacingM; anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
            }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
