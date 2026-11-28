import QtQuick
import QtQuick.Controls.Basic
import Loom

// The docked side pane (M3 standard side sheet: pushes content, max 400) with
// the queue and the lyrics as two tabs of a connected button group.
// Queue: Loop + Shuffle on top, history above Now playing, Roon Radio at the bottom
// (docs/roon-app-reference.md, help: the-queue). Rows are an expressive segmented list.
Rectangle {
    id: root
    property string tab: "queue"
    signal close
    signal tabSelected(string tab)
    // ⋯ menus: "queue" for a row, "queueAll" for the queue itself (TrackMenu.qml).
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    readonly property var zone: Roon.currentZone
    // Screenshot hook (--mock): row `from` held over row `to`, or dropped there.
    function shotDrag(from, to, drop) {
        if (drop) {
            Roon.moveQueueItem(list.model.get(from).id, list.model.get(to).id);
            return;
        }
        list.dragFrom = from;
        list.dropOn = to;
        const a = list.itemAtIndex(from), b = list.itemAtIndex(to);
        list.dragDy = a && b ? b.y - a.y + 8 : 0;
    }

    radius: Theme.radius("xl")
    color: Theme.surface
    clip: true

    Item {
        anchors.fill: parent
        anchors.margins: Ui.spacingM

        // Tabs on the left, actions on the right. When the pane is too narrow for both, the
        // tabs drop their labels (icons + tooltipped names) instead of running under the actions.
        Item {
            id: head
            width: parent.width
            height: 48
            readonly property bool compact: tabsFull.width + Ui.spacingS + actions.width > width
            ConnectedButtonGroup {
                id: tabsFull
                visible: false
                options: [{ text: "Queue", icon: "queue_music", value: "queue" }, { text: "Lyrics", icon: "lyrics", value: "lyrics" }]
            }
            ConnectedButtonGroup {
                anchors.verticalCenter: parent.verticalCenter
                value: root.tab
                options: head.compact ? [{ icon: "queue_music", value: "queue", name: "Queue" }, { icon: "lyrics", value: "lyrics", name: "Lyrics" }]
                                      : tabsFull.options
                onSelected: v => root.tabSelected(v)
            }
            Row {
                id: actions
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                // checked mirrors the zone; a click asks Roon for the next state.
                DIconButton {
                    visible: root.tab === "queue"
                    icon: root.zone.loop === "loop_one" ? "repeat_one" : "repeat"
                    checkable: true
                    checked: !!root.zone.loop && root.zone.loop !== "disabled"
                    tooltip: root.zone.loop === "loop_one" ? "Loop one" : root.zone.loop === "loop" ? "Loop" : "Loop off"
                    onClicked: Roon.setLoop(root.zone.loop === "disabled" || !root.zone.loop ? "loop" : root.zone.loop === "loop" ? "loop_one" : "disabled")
                }
                DIconButton { visible: root.tab === "queue"; icon: "shuffle"; checkable: true; checked: !!root.zone.shuffle; tooltip: "Shuffle"; onClicked: Roon.setShuffle(!root.zone.shuffle) }
                DIconButton {
                    id: queueMore
                    visible: root.tab === "queue"
                    icon: "more_vert"
                    tooltip: "Queue"
                    onClicked: root.itemMenu("queueAll", "", queueMore, {})
                }
                DIconButton { icon: "close"; tooltip: "Close"; onClicked: root.close() }
            }
        }

        LyricsView {
            visible: root.tab === "lyrics"
            anchors.top: head.bottom
            anchors.topMargin: Ui.spacingS
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Ui.spacingS
            anchors.rightMargin: Ui.spacingS
            fontSize: Ui.fontSizeXLarge
        }

        DButton {
            id: jumpNow
            z: 5
            visible: list.visible && list.userScrolled
            anchors.horizontalCenter: list.horizontalCenter
            anchors.bottom: list.bottom
            anchors.bottomMargin: Ui.spacingM
            variant: "tonal"
            iconName: "vertical_align_center"
            text: "Jump to now playing"
            buttonHeight: Ui.buttonHeightXS
            onClicked: { list.userScrolled = false; list.jumpToNow(); }
        }
        ListView {
            id: list
            visible: root.tab === "queue"
            anchors.top: head.bottom
            anchors.topMargin: Ui.spacingS
            anchors.bottom: radioRow.top
            anchors.bottomMargin: Ui.spacingS
            width: parent.width
            clip: true
            model: Roon.queue
            SmoothWheel {}
            spacing: 2
            // Drag-to-reorder on the handle (Roon: drag a row; it lands before the row it's dropped on
            // when moving up, after it when moving down). No flicking while a row is held.
            property int dragFrom: -1
            property int dropOn: -1
            property real dragDy: 0
            interactive: dragFrom < 0
            function dropIndexAt(yInList) {
                let i = indexAt(width / 2, contentY + yInList);
                if (i < 0)
                    i = yInList < 0 ? 0 : count - 1;
                return i;
            }
            // Roon opens the queue at the playing track; played ones are above it.
            function currentRow() {
                for (let i = 0; i < count; i++)
                    if (model.get(i).current)
                        return i;
                return -1;
            }
            // Roon: "8 tracks remaining (30:47)", counted from the playing track on.
            function remainingText() {
                const at = currentRow();
                let n = 0, secs = 0;
                for (let i = Math.max(0, at); i < count; i++) {
                    n++;
                    secs += model.get(i).length || 0;
                }
                return (n === 1 ? "1 track" : n + " tracks") + " remaining (" + Ui.formatTime(secs) + ")";
            }
            function jumpToNow() {
                const i = currentRow();
                if (i < 0)
                    return;
                autoPositioning = true;
                positionViewAtIndex(i, ListView.Beginning);
                autoPositioning = false;
            }
            // Any scroll the user makes (drag, flick, SmoothWheel's wheel) stops the automatic
            // positioning until they press "Jump to now playing" or reopen the queue.
            property bool userScrolled: false
            property bool autoPositioning: false
            property int nowRow: currentRow()
            // Rows update in place (RowModel diff), so only scrolling moves contentY; any move we
            // didn't make ourselves is the user's.
            onContentYChanged: if (!autoPositioning && visible && count > 0) userScrolled = true
            onNowRowChanged: if (!userScrolled) Qt.callLater(jumpToNow)   // the next track starts
            onVisibleChanged: if (visible) Qt.callLater(() => { list.jumpToNow(); list.userScrolled = false; })

            section.property: "played"
            section.delegate: StyledText {
                required property string section
                text: section === "true" ? "Played" : "Up next · " + list.remainingText()
                height: 36
                leftPadding: Ui.spacingS
                verticalAlignment: Text.AlignBottom
                bottomPadding: Ui.spacingXS
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeSmall
                font.weight: Ui.fontWeightMedium
            }
            delegate: ListRow {
                id: row
                required property int index
                required property string id
                required property string trackOid
                required property string title
                required property string artist
                required property string image
                required property int length
                required property bool played
                required property bool current
                required property bool fromRadio
                required property string addedBy
                readonly property var prev: list.model.get(index - 1)
                readonly property var next: list.model.get(index + 1)
                width: list.width
                height: 64
                first: index === 0 || prev.played !== played
                last: index === list.count - 1 || next.played !== played
                selected: current
                readonly property bool held: list.dragFrom === index
                opacity: held ? 1 : played ? 0.6 : 1
                restColor: held ? Theme.surfaceContainerHighest : Theme.surfaceContainerLow
                onClicked: Roon.playQueueFrom(row.id)
                // The held row follows the pointer above the others.
                z: list.dragFrom === index ? 10 : 0
                transform: Translate { y: list.dragFrom === row.index ? list.dragDy : 0 }

                CoverArt {
                    id: thumb
                    width: 44
                    height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    imageKey: row.image
                    requestSize: 100
                    radius: Theme.radius("s")
                    Rectangle { anchors.fill: parent; visible: row.current; radius: Theme.radius("s"); color: Theme.withAlpha(Theme.secondaryContainer, 0.8) }
                    NowPlayingBars { anchors.centerIn: parent; visible: row.current; color: Theme.onSecondaryContainer }
                }
                Column {
                    anchors.left: thumb.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: len.left
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: row.title; font.weight: Ui.fontWeightMedium; color: row.current ? Theme.onSecondaryContainer : Theme.onSurface }
                    StyledText {
                        width: parent.width
                        readonly property string who: row.fromRadio ? "Roon Radio" : (row.addedBy ? "Added by " + row.addedBy : "")
                        readonly property string baseSub: row.current ? "Now playing · " + row.artist : row.artist
                        text: who ? baseSub + " · " + who : baseSub
                        font.pixelSize: Ui.fontSizeSmall
                        color: row.current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                    }
                }
                StyledText {
                    id: len
                    anchors.right: rowMore.left
                    anchors.rightMargin: Ui.spacingXS
                    anchors.verticalCenter: parent.verticalCenter
                    text: Ui.formatTime(row.length)
                    font.pixelSize: Ui.fontSizeSmall
                    color: Theme.onSurfaceVariant
                }
                DIconButton {
                    id: rowMore
                    anchors.right: handle.left
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "more_horiz"
                    tooltip: "More"
                    onClicked: root.itemMenu("queue", row.id, rowMore, { title: row.title, subtitle: row.artist, image: row.image, current: row.current })
                }
                Item {
                    id: handle
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: Ui.iconSizeMedium
                    height: parent.height
                    DIcon {
                        anchors.centerIn: parent
                        // The playing track stays where it is (Roon's planner refuses to move it).
                        visible: row.fromRadio || !row.current
                        name: row.fromRadio ? "radio" : "drag_indicator"
                        size: Ui.iconSizeMedium
                        color: dragArea.pressed ? Theme.primary : Theme.onSurfaceVariant
                    }
                    // Its own press area: a press here never reaches the row (which would play from here).
                    MouseArea {
                        id: dragArea
                        anchors.fill: parent
                        anchors.margins: -Ui.spacingXS
                        enabled: !row.fromRadio && !row.current
                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        preventStealing: true
                        property real startY: 0
                        onPressed: mouse => {
                            startY = mapToItem(list, mouse.x, mouse.y).y;
                            list.dragDy = 0;
                            list.dragFrom = row.index;
                            list.dropOn = row.index;
                        }
                        onPositionChanged: mouse => {
                            if (list.dragFrom < 0)
                                return;
                            const yl = mapToItem(list, mouse.x, mouse.y).y;
                            list.dragDy = yl - startY;
                            list.dropOn = list.dropIndexAt(yl);
                        }
                        onReleased: {
                            const from = list.dragFrom, to = list.dropOn;
                            list.dragFrom = -1;
                            list.dragDy = 0;
                            if (from >= 0 && to >= 0 && to !== from)
                                Roon.moveQueueItem(list.model.get(from).id, list.model.get(to).id);
                        }
                        onCanceled: { list.dragFrom = -1; list.dragDy = 0; }
                    }
                }
            }
        }

        // Where the held row will land: a line on the side of the target row it goes to (outside the
        // rows, so a played row's dimming doesn't dim it).
        Rectangle {
            id: dropLine
            readonly property var target: list.dragFrom >= 0 && list.dropOn >= 0 && list.dropOn !== list.dragFrom ? list.itemAtIndex(list.dropOn) : null
            visible: target !== null
            z: 6
            x: list.x
            width: list.width
            height: 3
            radius: 1.5
            color: Theme.primary
            y: target ? list.y + target.y - list.contentY + (list.dropOn > list.dragFrom ? target.height + 1 : -1) - height / 2 : 0
        }
        ListRow {
            id: radioRow
            visible: root.tab === "queue"
            anchors.bottom: parent.bottom
            width: parent.width
            height: 64
            first: true
            last: true
            restColor: Theme.surfaceContainer
            DIcon { id: radioIcon; name: "radio"; anchors.verticalCenter: parent.verticalCenter }
            // The text ends at the switch: it elides there instead of running under it.
            Column {
                anchors.left: radioIcon.right
                anchors.leftMargin: Ui.spacingM
                anchors.right: radioToggle.left
                anchors.rightMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: "Roon Radio"; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; text: "Keeps the music going when the queue ends"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            }
            DToggle {
                id: radioToggle
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                checked: !!root.zone.radio
                onToggled: on => Roon.setRadio(on)
            }
        }
    }
}
