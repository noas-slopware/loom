import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The queue (Roon Ctrl+E; DMS QueuePane): tabs Queue | Lyrics, Loop / Shuffle / ⋮ (the queue's
// own menu) / ✕ on top; "Played" and "Up next · N tracks remaining (30:47)" sections (played rows
// dimmed); opens at the playing row and follows it until the user scrolls ("Jump to now playing"
// brings it back); rows: cover (bars on the playing one), title, artists + "Added by X" / "Roon
// Radio", length, ⋮, drag handle (drop = Roon.moveQueueItem; the playing row doesn't move).
// A click plays from that row. Roon Radio switch at the bottom.
// showTabs false = queue only (the phone's Now Playing has its own Lyrics tab).
Item {
    id: root
    property string tab: "queue"
    property bool showTabs: true
    property bool showClose: true
    signal close
    readonly property var zone: Roon.currentZone
    readonly property string loopMode: zone.loop || "disabled"

    // Shot hook: open the row menu of the first upcoming row, or the queue menu.
    function openFirstRowMenu() {
        for (let i = 0; i < list.count; i++) {
            const q = Roon.queue.get(i);
            if (!q.played && !q.current) {
                Router.window.openContextMenu("queue", q.id, { title: q.title, subtitle: q.artist, image: q.image, trackOid: q.trackOid });
                return;
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Controls.ToolBar {
            Layout.fillWidth: true
            position: Controls.ToolBar.Header
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                PageTabs {
                    visible: root.showTabs
                    tabs: [{ id: "queue", label: "Queue" }, { id: "lyrics", label: "Lyrics" }]
                    currentId: root.tab
                    onSelected: id => root.tab = id
                }
                Kirigami.Heading {
                    visible: !root.showTabs
                    level: 4
                    text: "Queue"
                }
                Item { Layout.fillWidth: true }
                Controls.ToolButton {
                    visible: root.tab === "queue"
                    icon.name: root.loopMode === "loop_one" ? "media-repeat-single" : "media-repeat-all"
                    text: root.loopMode === "loop_one" ? "Loop one" : root.loopMode === "loop" ? "Loop" : "Loop off"
                    display: Controls.AbstractButton.IconOnly
                    checked: root.loopMode !== "disabled"
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    onClicked: Roon.setLoop(root.loopMode === "disabled" ? "loop" : root.loopMode === "loop" ? "loop_one" : "disabled")
                }
                Controls.ToolButton {
                    visible: root.tab === "queue"
                    icon.name: "media-playlist-shuffle"
                    text: "Shuffle"
                    display: Controls.AbstractButton.IconOnly
                    checked: !!root.zone.shuffle
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    onClicked: Roon.setShuffle(!root.zone.shuffle)
                }
                Controls.ToolButton {
                    visible: root.tab === "queue"
                    icon.name: "overflow-menu"
                    text: "Queue actions"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    onClicked: Router.window.openContextMenu("queueAll", "", { title: "Queue" })
                }
                Controls.ToolButton {
                    visible: root.showClose
                    icon.name: "window-close"
                    text: "Close"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: "Close (Ctrl+E)"
                    onClicked: root.close()
                }
            }
        }

        LyricsView {
            visible: root.tab === "lyrics"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Kirigami.Units.largeSpacing
        }

        Item {
            visible: root.tab === "queue"
            Layout.fillWidth: true
            Layout.fillHeight: true

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: list.count === 0
                icon.name: "view-media-playlist"
                text: "The queue is empty"
            }

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                model: Roon.queue
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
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
                function currentRow() {
                    for (let i = 0; i < count; i++)
                        if (model.get(i).current)
                            return i;
                    return -1;
                }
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
                property bool userScrolled: false
                property bool autoPositioning: false
                property int nowRow: { count; Roon.queue; return currentRow(); }
                onMovementStarted: userScrolled = true
                onNowRowChanged: if (!userScrolled) Qt.callLater(jumpToNow)
                onCountChanged: if (!userScrolled) Qt.callLater(jumpToNow)
                onVisibleChanged: if (visible) Qt.callLater(() => { list.jumpToNow(); list.userScrolled = false; })
                Component.onCompleted: Qt.callLater(jumpToNow)

                section.property: "played"
                section.delegate: Kirigami.ListSectionHeader {
                    required property string section
                    width: ListView.view.width
                    text: section === "true" ? "Played" : "Up next · " + list.remainingText()
                }

                delegate: Controls.ItemDelegate {
                    id: row
                    required property int index
                    required property var model
                    readonly property string qid: model.id
                    required property string trackOid
                    required property string title
                    required property string artist
                    required property string image
                    required property int length
                    required property bool played
                    required property bool current
                    required property bool fromRadio
                    required property string addedBy
                    width: ListView.view.width
                    highlighted: current
                    opacity: list.dragFrom === index ? 0.85 : played ? 0.6 : 1
                    z: list.dragFrom === index ? 10 : 0
                    transform: Translate { y: list.dragFrom === row.index ? list.dragDy : 0 }
                    onClicked: Roon.playQueueFrom(row.qid)
                    readonly property color fg: highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    readonly property color fg2: highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        CoverImage {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.large
                            Layout.preferredHeight: Kirigami.Units.iconSizes.large
                            imageKey: row.image
                            requestSize: 120
                            Rectangle {
                                anchors.fill: parent
                                visible: row.current
                                radius: Kirigami.Units.cornerRadius
                                color: Qt.rgba(0, 0, 0, 0.45)
                            }
                            NowPlayingBars { anchors.centerIn: parent; visible: row.current; color: "white" }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                text: row.title
                                elide: Text.ElideRight
                                color: row.fg
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                readonly property string who: row.fromRadio ? "Roon Radio" : (row.addedBy ? "Added by " + row.addedBy : "")
                                readonly property string base: row.current ? "Now playing · " + row.artist : row.artist
                                text: who ? base + " · " + who : base
                                elide: Text.ElideRight
                                font: Ui.smallFont
                                color: row.fg2
                            }
                        }
                        Controls.Label {
                            text: Ui.formatTime(row.length)
                            color: row.fg2
                            font.features: { "tnum": 1 }
                        }
                        Controls.ToolButton {
                            icon.name: "overflow-menu"
                            text: "More"
                            display: Controls.AbstractButton.IconOnly
                            onClicked: Router.window.openContextMenu("queue", row.qid, { title: row.title, subtitle: row.artist, image: row.image, current: row.current, trackOid: row.trackOid })
                        }
                        Item {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.fillHeight: true
                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Kirigami.Units.iconSizes.small
                                height: width
                                visible: row.fromRadio || !row.current
                                source: row.fromRadio ? "radio" : "handle-sort"
                                color: row.fg2
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -Kirigami.Units.smallSpacing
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
            }
            // Where the held row lands: a line on the side of the target row it goes to.
            Rectangle {
                readonly property var target: list.dragFrom >= 0 && list.dropOn >= 0 && list.dropOn !== list.dragFrom ? list.itemAtIndex(list.dropOn) : null
                visible: target !== null
                z: 6
                width: list.width
                height: 2
                color: Kirigami.Theme.highlightColor
                y: target ? target.y - list.contentY + (list.dropOn > list.dragFrom ? target.height : 0) - 1 : 0
            }
            Controls.Button {
                z: 5
                visible: list.userScrolled && list.currentRow() >= 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Kirigami.Units.largeSpacing
                icon.name: "go-jump"
                text: "Jump to now playing"
                onClicked: { list.userScrolled = false; list.jumpToNow(); }
            }
        }

        Kirigami.Separator { Layout.fillWidth: true; visible: root.tab === "queue" }
        Controls.SwitchDelegate {
            visible: root.tab === "queue"
            Layout.fillWidth: true
            checked: !!root.zone.radio
            onToggled: Roon.setRadio(checked)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    source: "radio"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: "Roon Radio"; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "Keeps the music going when the queue ends"
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                }
                Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5 }
            }
        }
    }
}
