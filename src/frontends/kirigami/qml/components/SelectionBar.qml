import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's selection bar (the top bar once items are ticked): Select none, "<n> selected", Select all, Play, ⋯, Edit, Delete.
// Play, ⋯, Edit and Delete work on one item at a time (loomd's calls take one oid), so with several ticked they stay
// disabled and say so. Put it in a page header or above a list; the page owns the selection.
RowLayout {
    id: root
    property int count: 0
    property bool canPlay: true
    property bool canEdit: true
    property bool canDelete: true
    readonly property bool single: count === 1
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 30
    readonly property real touch: Kirigami.Settings.isMobile || Kirigami.Settings.tabletMode ? Kirigami.Units.gridUnit * 2.75 : 0
    signal cleared
    signal selectAll
    signal playClicked
    signal moreClicked(Item anchor)
    signal editClicked
    signal deleteClicked

    spacing: Kirigami.Units.smallSpacing

    Controls.ToolButton {
        icon.name: "window-close"
        text: "Select none"
        display: Controls.AbstractButton.IconOnly
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.cleared()
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: text + " (Ctrl+D)"
    }
    Controls.Label {
        Layout.fillWidth: true
        Layout.minimumWidth: implicitWidth
        text: root.count + " selected"
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }
    Controls.ToolButton {
        icon.name: "edit-select-all"
        text: "Select all"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextOnly
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.selectAll()
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: text + " (Ctrl+A)"
    }
    Controls.ToolButton {
        visible: root.canPlay
        enabled: root.single
        icon.name: "media-playback-start"
        text: "Play now"
        display: Controls.AbstractButton.IconOnly
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.playClicked()
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: root.single ? text : "Play works on one item at a time."
    }
    Controls.ToolButton {
        id: moreButton
        enabled: root.single
        icon.name: "overflow-menu"
        text: "More"
        display: Controls.AbstractButton.IconOnly
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.moreClicked(moreButton)
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: root.single ? text : "The menu works on one item at a time."
    }
    Controls.ToolButton {
        visible: root.canEdit
        enabled: root.single
        icon.name: "document-edit"
        text: "Edit"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.editClicked()
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: root.single ? text : "Edit works on one item at a time."
    }
    Controls.ToolButton {
        visible: root.canDelete
        enabled: root.single
        icon.name: "edit-delete"
        text: "Delete"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.deleteClicked()
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: root.single ? text : "Delete works on one item at a time."
    }
}
