pragma ComponentBehavior: Bound

import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The queue in the mini player: the playing track and what follows. A click opens the queue's own row menu.
DListView {
    id: list
    clip: true
    model: Roon.queue
    function toNow() {
        for (let i = 0; i < count; i++)
            if (model.get(i).current) { positionViewAtIndex(i, ListView.Beginning); returnToBounds(); return; }
    }
    Component.onCompleted: Qt.callLater(toNow)
    footer: Item { width: 1; height: Style.spacingS }
    delegate: StyledButton {
        id: row
        required property int index
        required property string id
        required property string title
        required property string artist
        required property string image
        required property int length
        required property bool played
        required property bool current
        width: list.width
        height: 52
        radius: Style.cornerRadiusM
        color: current ? Style.primaryContainer : "transparent"
        Accessible.name: title
        readonly property color ink: current ? Style.onPrimaryContainer : Style.surfaceText
        onClicked: menu.get().open()
        StateLayer { control: row; stateColor: row.ink }
        CoverArt { id: art; x: Style.spacingXS; anchors.verticalCenter: parent.verticalCenter; width: 40; height: 40; radius: Style.cornerRadiusS; imageKey: row.image; requestSize: 100; opacity: row.played ? 0.6 : 1 }
        Column {
            anchors.left: art.right
            anchors.leftMargin: Style.spacingM
            anchors.right: time.left
            anchors.rightMargin: Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            opacity: row.played ? 0.6 : 1
            LineText { width: parent.width; text: row.title; color: row.ink; font.weight: Style.fontWeightMedium; elide: Text.ElideRight }
            LineText { width: parent.width; visible: text !== ""; text: row.artist; color: row.current ? row.ink : Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; elide: Text.ElideRight }
        }
        LineText { id: time; anchors.right: parent.right; anchors.rightMargin: Style.spacingS; anchors.verticalCenter: parent.verticalCenter; text: row.length ? Ui.formatTime(row.length) : ""; color: row.current ? row.ink : Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        Lazy {
            id: menu
            ActionMenu {
                x: parent.width - width
                y: parent.height
                items: (parent.current ? [] : [{ text: "Play this now", icon: "play_arrow", action: "playNow" }]).concat([
                    { text: "Play from here", icon: "playlist_play", action: "playFromHere" },
                    { text: "Remove", icon: "playlist_remove", action: "remove" }
                ])
                onTriggered: a => Roon.itemAction("queue", parent.id, a, {})
            }
        }
    }
    LineText { anchors.centerIn: parent; visible: list.count === 0; text: "Nothing queued"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeLarge }
}
