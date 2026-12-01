import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's table browsers (My Tracks [N5c], Compositions [N5b]): no sort dropdown, the column
// headers sort. The active header is in the accent colour with ▲/▼; clicking it again flips the
// direction, another header starts ascending; "#" doesn't sort. Remembered per page (Roon.sorts).
// columns: [{role, title, sort ("" = not sortable), width (px) | flex, art (cover + text), tnum}]
Item {
    id: root
    property var rows: null
    property string title
    property string noun
    property string sortPage
    property var columns: []
    property bool showMore: false
    property string placeholderIcon: "music_note"
    signal activated(var row)
    signal moreRequested(var row, var anchorItem)

    readonly property real margin: Ui.spacingXL
    readonly property var sort: Roon.sorts[sortPage] || ({})
    readonly property real moreWidth: showMore ? 40 + Ui.spacingS : 0
    // Fixed columns keep their width, the rest share what's left by flex.
    function widths(total) {
        const gaps = Ui.spacingL * (root.columns.length - 1);
        let fixed = 0, flex = 0;
        for (const c of root.columns) { if (c.width) fixed += c.width; else flex += c.flex || 1; }
        const room = Math.max(0, total - fixed - gaps - root.moreWidth - Ui.spacingL * 2);
        return root.columns.map(c => c.width ? c.width : room * (c.flex || 1) / flex);
    }

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        spacing: 2
        model: root.rows
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        readonly property var colWidths: root.widths(width)
        header: Column {
            width: list.width
            bottomPadding: Ui.spacingS
            spacing: Ui.spacingL
            PageHeader {
                title: root.title
                subtitle: root.rows && root.rows.count > 0 ? root.rows.count + " " + root.noun
                        : root.rows && root.rows.loading ? "Loading…" : "Nothing here yet."
            }
            // Column headers.
            Item {
                width: parent.width
                height: 36
                Row {
                    x: Ui.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingL
                    Repeater {
                        model: root.columns
                        delegate: Item {
                            id: head
                            required property var modelData
                            required property int index
                            readonly property bool active: modelData.sort !== "" && root.sort.key === modelData.sort
                            width: list.colWidths[index] || 0
                            height: 32
                            Rectangle {
                                anchors.fill: headRow
                                anchors.margins: -Ui.spacingXS
                                radius: Theme.radius("s")
                                visible: head.modelData.sort !== ""
                                color: headMouse.pressed ? Theme.withAlpha(Theme.onSurface, Ui.pressOpacity)
                                     : headMouse.containsMouse ? Theme.withAlpha(Theme.onSurface, Ui.hoverOpacity) : "transparent"
                            }
                            Row {
                                id: headRow
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Ui.spacingXS
                                StyledText {
                                    text: head.modelData.title
                                    anchors.verticalCenter: parent.verticalCenter
                                    font.pixelSize: Ui.fontSizeSmall
                                    font.weight: Ui.fontWeightBold
                                    color: head.active ? Theme.primary : Theme.onSurfaceVariant
                                }
                                DIcon {
                                    visible: head.active
                                    name: root.sort.asc ? "arrow_drop_up" : "arrow_drop_down"
                                    size: Ui.iconSizeMedium
                                    color: Theme.primary
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            MouseArea {
                                id: headMouse
                                anchors.fill: headRow
                                anchors.margins: -Ui.spacingXS
                                enabled: head.modelData.sort !== ""
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Roon.chooseSort(root.sortPage, head.modelData.sort)
                            }
                        }
                    }
                }
            }
        }
        delegate: ListRow {
            id: row
            required property int index
            required property var model
            width: list.width
            height: 60
            first: index === 0
            last: index === list.count - 1
            readonly property bool nowPlaying: !!row.model.trackKey && row.model.trackKey === Roon.nowPlayingInfo.trackKey
            selected: nowPlaying
            onClicked: root.activated(root.rows.get(index))
            onContextRequested: (x, y) => { if (root.showMore) root.moreRequested(root.rows.get(index), row.pointerAt(x, y)); }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingL
                Repeater {
                    model: root.columns
                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        width: list.colWidths[index] || 0
                        height: 44
                        Row {
                            visible: !!cell.modelData.art
                            anchors.fill: parent
                            spacing: Ui.spacingM
                            Item {
                                width: 44; height: 44
                                CoverArt {
                                    anchors.fill: parent
                                    visible: !row.nowPlaying
                                    radius: Theme.radius("s")
                                    requestSize: 88
                                    imageKey: row.model.image || ""
                                    placeholderIcon: root.placeholderIcon
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    visible: row.nowPlaying
                                    radius: Theme.radius("s")
                                    color: Theme.withAlpha(Theme.secondaryContainer, 0.85)
                                    NowPlayingBars { anchors.centerIn: parent; color: Theme.onSecondaryContainer }
                                }
                            }
                            StyledText {
                                width: parent.width - 44 - Ui.spacingM
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.model[cell.modelData.role] || ""
                                font.pixelSize: Ui.fontSizeLarge
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                                elide: Text.ElideRight
                            }
                        }
                        StyledText {
                            visible: !cell.modelData.art
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.model[cell.modelData.role] || ""
                            color: Theme.onSurfaceVariant
                            elide: Text.ElideRight
                            font.features: cell.modelData.tnum ? { "tnum": 1 } : ({})
                        }
                    }
                }
            }
            DIconButton {
                id: moreButton
                visible: root.showMore
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "more_horiz"
                tooltip: "More"
                onClicked: root.moreRequested(root.rows.get(row.index), moreButton)
            }
        }
    }
}
