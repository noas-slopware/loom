import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A Roon shelf: section header (Heading + ‹ › + MORE) over a horizontal list.
// model / delegate as for a ListView (delegate width = itemWidth); showMore adds the MORE
// button (more() signal). Hidden when the model is empty unless keepWhenEmpty. `headerExtra`
// items (e.g. a PageTabs or a SortButton) can be put in the header row via the default
// property `extra`.
ColumnLayout {
    id: root
    property string title
    property var model
    property alias delegate: list.delegate
    property alias list: list
    property real itemWidth: Kirigami.Units.gridUnit * 10
    property real itemHeight: itemWidth + Kirigami.Units.gridUnit * 4
    property bool showMore: false
    property string moreText: "More"
    property bool keepWhenEmpty: false
    property bool showArrows: true            // ‹ › in the header (a phone swipes instead)
    default property alias extra: extraRow.data
    property Component lead: null             // a cell before the model's first one, not one of its rows
    // A shelf builds its covers only while it is within about a screen of the page's view: a Home with a
    // dozen shelves used to build all of them (hundreds of cells) before the first frame. The row
    // keeps its height meanwhile, so nothing moves when it fills in.
    readonly property int modelCount: {
        const m = root.model;
        if (m === null || m === undefined)
            return 0;
        if (typeof m === "number")
            return m;
        if (m.length !== undefined)
            return m.length;
        return m.count !== undefined ? m.count : list.count;
    }
    property bool near: false
    readonly property int count: near ? list.count : modelCount
    signal more

    // The page's own scroller: the nearest Flickable above (none = built at once).
    readonly property Item scroller: {
        let p = root.parent;
        while (p && !(p instanceof Flickable))
            p = p.parent;
        return p;
    }
    // One way: once built a shelf stays built (it keeps its scroll position), and nothing is checked
    // after that. y is 0 until the page has laid its shelves out, which says nothing yet.
    function checkNear() {
        const f = root.scroller;
        if (!f) {
            root.near = true;
            return;
        }
        const y = root.mapToItem(f.contentItem, 0, 0).y;
        if (y <= 0 && !settled)
            return;
        if (y < f.contentY + f.height * 1.2)
            root.near = true;
    }
    // A shelf at the very top of its page really is at y 0: after a moment that counts as laid out.
    property bool settled: false
    Timer { interval: 500; running: !root.near; onTriggered: { root.settled = true; root.checkNear(); } }
    // A Timer, not Qt.callLater: that one still runs after the shelf is destroyed (a rebuilt page) and throws.
    Timer { id: nearTimer; interval: 0; onTriggered: root.checkNear() }
    Component.onCompleted: nearTimer.start()
    onHeightChanged: if (!near) nearTimer.restart()
    onYChanged: if (!near) nearTimer.restart()
    Connections {
        target: root.scroller
        enabled: !root.near
        function onContentYChanged() { root.checkNear(); }
        function onContentHeightChanged() { root.checkNear(); }
    }

    visible: keepWhenEmpty || root.count > 0
    spacing: Kirigami.Units.smallSpacing

    // The tallest implicit height among the cells built so far (0 until there is one).
    property real cellsHeight: 0
    function refit() {
        let h = 0;
        const kids = list.contentItem ? list.contentItem.children : [];
        for (let i = 0; i < kids.length; i++) {
            const c = kids[i];
            if (c && c.visible && c.implicitHeight > h)
                h = c.implicitHeight;
        }
        if (h > 0 && Math.abs(h - cellsHeight) >= 0.5)
            cellsHeight = h;
    }
    Timer { id: refitTimer; interval: 0; onTriggered: root.refit() }

    // Heading, then its tabs / sort, the arrows and More. Where the heading would not fit beside them ("New releases f..."
    // on a phone) the tabs and the sort go on a second line under it.
    GridLayout {
        id: head
        Layout.fillWidth: true
        visible: root.title !== "" || root.showMore
        rows: 2
        columnSpacing: Kirigami.Units.smallSpacing
        rowSpacing: Kirigami.Units.smallSpacing
        readonly property int nArrows: root.showArrows && list.contentWidth > list.width + 1 ? 2 : 0
        readonly property bool stacked: extraRow.visibleChildren.length > 0
            && heading.implicitWidth + extraRow.implicitWidth + moreButton.implicitWidth * (root.showMore ? 1 : 0)
               + nArrows * prevButton.implicitWidth + columnSpacing * (3 + nArrows) > root.width
        Kirigami.Heading {
            id: heading
            Layout.row: 0
            Layout.column: 0
            Layout.fillWidth: true
            level: 2
            text: root.title
            elide: Text.ElideRight
        }
        RowLayout {
            id: extraRow
            Layout.row: head.stacked ? 1 : 0
            Layout.column: head.stacked ? 0 : 1
            Layout.columnSpan: head.stacked ? 4 : 1
            spacing: Kirigami.Units.smallSpacing
        }
        Controls.ToolButton {
            id: prevButton
            Layout.row: 0
            Layout.column: head.stacked ? 1 : 2
            visible: root.showArrows && list.contentWidth > list.width + 1
            enabled: !list.atXBeginning
            icon.name: "go-previous"
            text: "Previous"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(-1)
        }
        Controls.ToolButton {
            Layout.row: 0
            Layout.column: head.stacked ? 2 : 3
            visible: root.showArrows && list.contentWidth > list.width + 1
            enabled: !list.atXEnd
            icon.name: "go-next"
            text: "Next"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(1)
        }
        Controls.ToolButton {
            id: moreButton
            Layout.row: 0
            Layout.column: head.stacked ? 3 : 4
            visible: root.showMore
            text: root.moreText
            onClicked: root.more()
        }
    }

    ListView {
        id: list
        Layout.fillWidth: true
        // As tall as its tallest cell: itemHeight is only the guess for the rows before any cell exists, so a shelf
        // never leaves a blank band under its captions (the visible gap between two sections is then the section gap).
        Layout.preferredHeight: root.cellsHeight > 0 ? root.cellsHeight : root.itemHeight
        orientation: ListView.Horizontal
        model: root.near ? root.model : null
        spacing: Kirigami.Units.largeSpacing
        header: root.near ? root.lead : null
        // It comes and goes while the shelf shows: one still at its start stays there.
        onHeaderItemChanged: if (contentX < root.itemWidth / 2) Qt.callLater(positionViewAtBeginning)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: width
        onCountChanged: refitTimer.restart()
        onContentWidthChanged: refitTimer.restart()
        function page(dir) {
            anim.stop();
            anim.from = contentX;
            anim.to = Math.max(originX, Math.min(originX + contentWidth - width, contentX + dir * Math.max(root.itemWidth, width - root.itemWidth)));
            anim.start();
        }
        NumberAnimation { id: anim; target: list; property: "contentX"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
    }
}
