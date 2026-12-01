import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Manage Tags for the open album (or, target "genre", the open genre page): every tag
// with a check for the ones it has (smart tags fill themselves, so they're read-only), plus
// "New tag". M3E menu surface.
Popup {
    id: root
    focus: true
    property string target: "album"
    property string kind: ""   // "" = the open album/target page
    property string oid: ""
    // A selection's tags (the bar's ⋯ > Add to tag): the picker names every item at once.
    property var oids: []
    // The queue's Add to tag (docs: Queue tags and export): kind "queueAll" with scope previous | upcoming | all.
    property string scope: "all"
    readonly property bool forQueue: kind === "queueAll"
    width: 320
    height: Math.min(480, content.implicitHeight + padding * 2)
    padding: Ui.spacingS
    margins: Ui.spacingS
    background: Rectangle {
        color: Theme.surfaceContainerLow
        radius: Theme.radius("l")
        border.width: 1
        border.color: Theme.withAlpha(Theme.outlineVariant, 0.5)
    }
    onAboutToShow: forQueue ? Roon.loadTagsForQueue(scope) : oids.length > 0 ? Roon.muse("loadTagsFor", { kind: kind, oids: oids }) : kind ? Roon.loadTagsFor(kind, oid) : (target && target !== "album" ? Roon.loadTagsFor(target, "") : Roon.loadTags())

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        id: content
        spacing: Ui.spacingS
        StyledText { leftPadding: Ui.spacingS; topPadding: Ui.spacingXS; text: "Tags"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
        // New tag: type a name, Enter or Add creates it and tags the target.
        Rectangle {
            visible: !root.forQueue
            width: parent.width
            height: visible ? 44 : 0
            radius: Theme.radius("s")
            color: Theme.surfaceContainerHighest
            TextInput {
                id: newTag
                anchors.left: parent.left
                anchors.right: addButton.left
                anchors.leftMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                font.family: Theme.fontFamily
                font.pixelSize: Ui.fontSizeMedium
                color: Theme.onSurface
                clip: true
                onAccepted: addButton.clicked()
                StyledText {
                    visible: !newTag.text && !newTag.activeFocus
                    text: "New tag"
                    color: Theme.onSurfaceVariant
                }
            }
            DIconButton {
                id: addButton
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "add"
                enabled: newTag.text.trim() !== ""
                tooltip: "Create and add"
                onClicked: { Roon.createTagForAlbum(newTag.text); newTag.text = ""; }
            }
        }
        ListView {
            width: parent.width
            height: Math.min(contentHeight, 360)
            clip: true
            spacing: 2
            model: Roon.tags
            boundsBehavior: Flickable.StopAtBounds
            SmoothWheel {}
            delegate: ListRow {
                id: tagRow
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 48
                first: index === 0
                last: index === ListView.view.count - 1
                selected: modelData.checked || !!modelData.partial
                enabled: modelData.editable
                opacity: modelData.editable ? 1 : 0.6
                // A tag only some of the tracks have (partial) goes onto all of them.
                onClicked: Roon.tagTarget(modelData.oid, !modelData.checked)
                DIcon {
                    id: check
                    anchors.verticalCenter: parent.verticalCenter
                    name: tagRow.modelData.checked ? "check_box" : tagRow.modelData.partial ? "indeterminate_check_box" : "check_box_outline_blank"
                    filled: tagRow.modelData.checked || !!tagRow.modelData.partial
                    color: tagRow.modelData.checked || tagRow.modelData.partial ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                }
                StyledText {
                    anchors.left: check.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: count.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: tagRow.modelData.name + (tagRow.modelData.editable ? "" : " · smart")
                }
                StyledText {
                    id: count
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: tagRow.modelData.count || ""
                    color: Theme.onSurfaceVariant
                }
            }
        }
        StyledText {
            visible: Roon.tags.length === 0
            leftPadding: Ui.spacingS
            bottomPadding: Ui.spacingS
            text: "You have no tags."
            color: Theme.onSurfaceVariant
        }
    }
}
