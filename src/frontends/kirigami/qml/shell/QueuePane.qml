import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The queue (Roon Ctrl+E): tabs Queue | Lyrics, Loop / Shuffle / ⋮ (the queue's own menu) / ✕ on
// top; under them Roon's header ("N tracks remaining (m:ss)", "1 track remaining (m:ss)" or
// "Nothing queued", read from Roon.queueInfo) with the clear link (queueInfo.clearLabel -> clearQueueAuto,
// by click and by long press). Rows follow their `kind` (now, upcoming, played, skipped, thumbsUp):
// played ones dimmed, consecutive skipped ones folded into one "N skipped items" row with Expand /
// Collapse. Right click or long press on a row selects it (a tap then toggles rows while anything is
// selected); the selection bar says "<n> selected" with Move to next / Move to end, Remove from queue
// and close. Rows: cover (bars on the playing one), title, artists + "Added by X", length, thumbs up
// (radio picks), ⋮, drag handle (Roon.moveQueueItem; the playing row doesn't move). A click plays from
// that row. At the bottom the Roon Radio panel: idle (switch Yes / No) or running (seed, library-only
// switch, End).
// showTabs false = queue only (the phone's Now Playing has its own Lyrics tab).
Item {
    id: root
    property string tab: "queue"
    property bool showTabs: true
    property bool showClose: true
    signal close
    readonly property var zone: Roon.currentZone
    readonly property string loopMode: zone.loop || "disabled"
    readonly property var qi: Roon.queueInfo || ({})
    readonly property var ri: Roon.radioInfo || ({})
    readonly property int remainingCount: Number(qi.trackCountRemaining) || 0

    // The rows as the list shows them: section labels, rows, and skipped groups.
    property var entries: []
    property var expanded: ({})          // first row id of a skipped group -> true while open
    property var selected: ({})          // queue row id -> true
    readonly property int selectedCount: Object.keys(selected).length
    readonly property bool phone: Router.window ? Router.window.compact : false
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 30
    readonly property var rec: Roon.radioRecommendation || ({})
    readonly property string myName: { const p = (Roon.profiles || []).find(x => x.id === Roon.profileId); return p ? String(p.name) : ""; }
    // "Played 100% by <profile> <when>": when = today, yesterday, "n days ago", else the date.
    function whenText(iso) {
        if (!iso)
            return "";
        const d = new Date(iso);
        if (isNaN(d.getTime()))
            return "";
        const days = Math.floor((new Date().setHours(0, 0, 0, 0) - new Date(d).setHours(0, 0, 0, 0)) / 86400000);
        if (days <= 0) return "today";
        if (days === 1) return "yesterday";
        if (days < 30) return days + " days ago";
        return d.toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }
    // The queue row's album (the row has no key of its own: the item menu's answer has it).
    property string albumAsk: ""
    function goAlbum(id) {
        albumAsk = String(id);
        Roon.itemMenu("queue", albumAsk, {});
    }
    Connections {
        target: Roon
        function onTrackMenuChanged() {
            const t = Roon.trackMenu || ({});
            if (root.albumAsk === "" || String(t.oid) !== root.albumAsk)
                return;
            root.albumAsk = "";
            const e = ((t.menu && t.menu.entries) || []).find(x => x.id === "goAlbum");
            const key = e && e.open ? e.open.key : t.albumKey;
            if (key)
                Router.go("album", String(key));
        }
    }
    function headerText() {
        if (qi.liveRadio)
            return phone ? "Live Radio" : "Live radio playing";
        const n = remainingCount;
        if (n <= 0)
            return "Nothing queued";
        if (phone)
            return n + " remaining";
        return (n === 1 ? "1 track" : n + " tracks") + " remaining (" + Ui.formatTime(Number(qi.lengthSecondsRemaining) || 0) + ")";
    }
    function rowKind(r) {
        return r.kind || (r.current ? "now" : r.played ? "played" : "upcoming");
    }
    function rebuild() {
        const out = [], m = Roon.queue, n = m ? m.count : 0;
        let sawNow = false, sawUpcoming = false;
        for (let i = 0; i < n; ) {
            const r = m.get(i), k = rowKind(r);
            if (k === "skipped") {
                let j = i;
                while (j < n && rowKind(m.get(j)) === "skipped")
                    j++;
                const key = String(r.id), open = !!expanded[key];
                out.push({ type: "skipped", key: key, count: j - i, open: open });
                if (open)
                    for (let q = i; q < j; q++)
                        out.push({ type: "row", row: m.get(q), kind: "skipped" });
                i = j;
                continue;
            }
            if (k === "now" && !sawNow) {
                sawNow = true;
                out.push({ type: "section", text: "Now playing" });
            } else if (k === "upcoming" && !sawUpcoming) {
                sawUpcoming = true;
                out.push({ type: "section", text: "Upcoming" });
            }
            out.push({ type: "row", row: r, kind: k });
            i++;
        }
        entries = out;
    }
    property real keepY: 0
    Timer {
        id: rebuildTimer
        interval: 0
        onTriggered: { root.keepY = list.contentY; root.rebuild(); Qt.callLater(root.restoreScroll); }
    }
    function restoreScroll() {
        if (list.userScrolled)
            list.contentY = Math.min(keepY, Math.max(0, list.contentHeight - list.height));
    }
    Connections {
        target: Roon.queue
        function onModelReset() { rebuildTimer.restart(); }
        function onRowsInserted() { rebuildTimer.restart(); }
        function onRowsRemoved() { rebuildTimer.restart(); }
        function onDataChanged() { rebuildTimer.restart(); }
        function onLayoutChanged() { rebuildTimer.restart(); }
        function onCountChanged() { rebuildTimer.restart(); }
    }
    onExpandedChanged: rebuildTimer.restart()
    onVisibleChanged: if (visible) Router.queuePane = root
    Component.onCompleted: { rebuild(); if (visible) Router.queuePane = root; }

    function isSelected(id) { return !!selected[String(id)]; }
    function toggleSelected(id) {
        const s = Object.assign({}, selected);
        if (s[String(id)]) delete s[String(id)]; else s[String(id)] = true;
        selected = s;
    }
    function clearSelection() { selected = ({}); }
    // The selection bar's Move: the selected rows (queue order) to the next slot or the end.
    function moveSelected(to) {
        Roon.muse("queueMoveTo", { ids: selectedIds(), to: to });
        clearSelection();
    }
    // A row dragged from list index `from` onto `to`: a selection moves as a whole (queueMoveItems, before or after the row
    // dropped on, never the playing item), a single row moves alone.
    function dropRows(from, to) {
        const a = list.rowAt(from), b = list.rowAt(to);
        if (!a || !b || to === from)
            return;
        if (selectedCount > 1 && isSelected(a.id)) {
            if (isSelected(b.id))
                return;
            const ids = selectedIds().filter(id => id !== currentId());
            Roon.muse("queueMoveItems", { ids: ids, where: to > from ? "after" : "before", relativeTo: String(b.id) });
            clearSelection();
        } else {
            Roon.moveQueueItem(String(a.id), String(b.id));
        }
    }
    // Shot hooks: Move to end, and a multi-drag of the two selected rows onto the last row.
    function shotMoveEnd() { selectUpcoming(2); moveSelected("end"); }
    function shotMultiDrag() {
        selectUpcoming(2);
        let first = -1;
        for (let i = 0; i < entries.length; i++)
            if (entries[i].type === "row" && isSelected(entries[i].row.id)) { first = i; break; }
        if (first >= 0)
            dropRows(first, entries.length - 1);
    }
    function currentId() {
        for (let i = 0; i < Roon.queue.count; i++)
            if (Roon.queue.get(i).current)
                return String(Roon.queue.get(i).id);
        return "";
    }
    // Roon's selection menu (queue_menu_selection): every rule reads the rows' kind and addedBy.
    function selectWhere(what) {
        const m = Roon.queue, s = {};
        let from = false;
        for (let i = 0; i < m.count; i++) {
            const r = m.get(i), id = String(r.id), k = rowKind(r);
            let on = false;
            switch (what) {
            case "all": on = true; break;
            case "played": on = k === "played"; break;
            case "skipped": on = k === "skipped"; break;
            case "mine": on = !!r.addedBy && r.addedBy === myName; break;
            case "others": on = !!r.addedBy && r.addedBy !== myName; break;
            case "here":
                if (selected[id]) from = true;
                on = from;
                break;
            }
            if (on) s[id] = true;
        }
        selected = s;
    }
    readonly property bool hasOthers: { Roon.queue.count; entries; for (let i = 0; i < Roon.queue.count; i++) { const a = Roon.queue.get(i).addedBy; if (a && a !== myName) return true; } return false; }
    readonly property bool hasPlayed: { entries; for (let i = 0; i < Roon.queue.count; i++) if (rowKind(Roon.queue.get(i)) === "played") return true; return false; }
    readonly property bool hasSkipped: { entries; for (let i = 0; i < Roon.queue.count; i++) if (rowKind(Roon.queue.get(i)) === "skipped") return true; return false; }
    // Ctrl+A / Ctrl+D / Delete while rows are selected (the pages' own Ctrl+A and Ctrl+D stay theirs).
    readonly property bool keysOn: visible && tab === "queue" && selectedCount > 0 && Router.queuePane === root
    Shortcut { sequence: "Ctrl+A"; enabled: root.keysOn; onActivated: root.selectWhere("all") }
    Shortcut { sequence: "Ctrl+D"; enabled: root.keysOn; onActivated: root.clearSelection() }
    Shortcut { sequence: "Delete"; enabled: root.keysOn; onActivated: root.removeSelected() }
    function removeSelected() {
        for (const id of selectedIds())
            Roon.removeQueueItem(id);
        clearSelection();
    }
    // Selected ids in the queue's own order (Move keeps it).
    function selectedIds() {
        const ids = [], m = Roon.queue;
        for (let i = 0; i < m.count; i++) {
            const id = String(m.get(i).id);
            if (selected[id]) ids.push(id);
        }
        return ids;
    }

    // Shot hook: open the row menu of the first upcoming row, or the queue menu.
    function openFirstRowMenu() {
        for (let i = 0; i < Roon.queue.count; i++) {
            const q = Roon.queue.get(i);
            if (rowKind(q) === "upcoming") {
                Router.window.openContextMenu("queue", q.id, { context: "queue", title: q.title, subtitle: q.artist, image: q.image, trackOid: q.trackOid });
                return;
            }
        }
    }
    // Shot hooks: the click menu of the row that has parts (View parts...), and its parts view (with a part's menu).
    function partsRowIndex() {
        for (let i = 0; i < entries.length; i++)
            if (entries[i].type === "row" && entries[i].row.viewParts)
                return i;
        return -1;
    }
    function shotRowMenu() {
        const i = partsRowIndex(), it = i >= 0 ? list.itemAtIndex(i) : null;
        if (!it)
            return;
        rowMenu.qid = String(entries[i].row.id);
        rowMenu.current = false;
        rowMenu.viewParts = true;
        rowMenu.popup(it, Math.max(0, it.width - Kirigami.Units.gridUnit * 13), it.height);
    }
    function shotParts(what) {
        const i = partsRowIndex();
        if (i >= 0)
            partsDialog.openFor(String(entries[i].row.id));
        if (what === "menu")
            partsDialog.shotMenu();
    }
    // Shot hook: select the first two upcoming rows, as a right click on each would.
    function selectUpcoming(n) {
        const s = {};
        let c = 0;
        for (let i = 0; i < Roon.queue.count && c < (Number(n) || 2); i++) {
            const q = Roon.queue.get(i);
            if (rowKind(q) === "upcoming") { s[String(q.id)] = true; c++; }
        }
        selected = s;
    }
    function expandSkipped() {
        const e = {};
        for (const x of entries) if (x.type === "skipped") e[x.key] = true;
        expanded = e;
    }

    // Roon's queue row menu (menu_queue_row), opened by clicking a row. One for the whole pane; "View parts..." shows
    // for a recording of several tracks (the row's viewParts) and opens Roon's parts view.
    QueuePartsDialog { id: partsDialog }
    SheetMenu {
        id: rowMenu
        property string qid: ""
        property bool current: false
        property bool viewParts: false
        // Roon's phone menu words them in title case ("Play This Now", "Play From Here", "Go To Album", "View Parts").
        Controls.MenuItem {
            text: root.phone ? "Play This Now" : "Play this now"
            icon.name: "media-playback-start"
            visible: !rowMenu.current
            height: visible ? implicitHeight : 0
            onTriggered: Roon.itemAction("queue", rowMenu.qid, "playNow", {})
        }
        Controls.MenuItem { text: root.phone ? "Play From Here" : "Play from here"; icon.name: "media-seek-forward"; onTriggered: Roon.itemAction("queue", rowMenu.qid, "playFromHere", {}) }
        Controls.MenuItem {
            text: "Go To Album"
            icon.name: "media-album-cover"
            visible: root.phone
            height: visible ? implicitHeight : 0
            onTriggered: root.goAlbum(rowMenu.qid)
        }
        Controls.MenuItem { text: "Remove"; icon.name: "list-remove"; onTriggered: Roon.itemAction("queue", rowMenu.qid, "remove", {}) }
        Controls.MenuItem {
            text: root.phone ? "View Parts" : "View parts..."
            icon.name: "view-list-details"
            visible: rowMenu.viewParts
            height: visible ? implicitHeight : 0
            onTriggered: partsDialog.openFor(rowMenu.qid)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- top bar, or the selection bar while rows are selected
        Controls.ToolBar {
            Layout.fillWidth: true
            position: Controls.ToolBar.Header
            contentItem: Item {
              implicitHeight: Math.max(topRow.implicitHeight, selRow.implicitHeight)
              RowLayout {
                id: topRow
                anchors.fill: parent
                spacing: Kirigami.Units.smallSpacing
                visible: root.selectedCount === 0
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
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: Roon.setLoop(root.loopMode === "disabled" ? "loop" : root.loopMode === "loop" ? "loop_one" : "disabled")
                }
                Controls.ToolButton {
                    visible: root.tab === "queue"
                    icon.name: "media-playlist-shuffle"
                    text: "Shuffle"
                    display: Controls.AbstractButton.IconOnly
                    checked: !!root.zone.shuffle
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: Roon.setShuffle(!root.zone.shuffle)
                }
                Controls.ToolButton {
                    visible: root.tab === "queue"
                    icon.name: "overflow-menu"
                    text: "Queue actions"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: Router.window.openContextMenu("queueAll", "", { title: "Queue" })
                }
                Controls.ToolButton {
                    visible: root.showClose
                    icon.name: "window-close"
                    text: "Close"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Close (Ctrl+E)"
                    onClicked: root.close()
                }
              }
              // The selection bar.
              RowLayout {
                id: selRow
                anchors.fill: parent
                anchors.leftMargin: Kirigami.Units.largeSpacing
                visible: root.selectedCount > 0
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    text: root.selectedCount + " selected"
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Controls.ToolButton {
                    id: moveBtn
                    icon.name: "go-jump"
                    text: "Move"
                    display: Controls.AbstractButton.TextBesideIcon
                    onClicked: moveMenu.popup(moveBtn, 0, moveBtn.height)
                    SheetMenu {
                        id: moveMenu
                        Controls.MenuItem {
                            text: "Move to next"
                            icon.name: "go-up"
                            onTriggered: root.moveSelected("next")
                        }
                        Controls.MenuItem {
                            text: "Move to end"
                            icon.name: "go-down"
                            onTriggered: root.moveSelected("end")
                        }
                    }
                }
                Controls.ToolButton {
                    icon.name: "list-remove"
                    text: "Remove from queue"
                    display: root.width > Kirigami.Units.gridUnit * 34 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && display === Controls.AbstractButton.IconOnly)
                    Controls.ToolTip.text: text
                    onClicked: root.removeSelected()
                }
                Controls.ToolButton {
                    id: selMore
                    icon.name: "overflow-menu"
                    text: "Selection"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: selMenu.popup(selMore, selMore.width - selMenu.width, selMore.height)
                    SheetMenu {
                        id: selMenu
                        Controls.MenuItem { text: "Select all"; onTriggered: root.selectWhere("all") }
                        Controls.MenuItem { text: "Select none"; onTriggered: root.clearSelection() }
                        Controls.MenuItem { text: "Select played"; visible: root.hasPlayed; height: visible ? implicitHeight : 0; onTriggered: root.selectWhere("played") }
                        Controls.MenuItem { text: "Select skipped"; visible: root.hasSkipped; height: visible ? implicitHeight : 0; onTriggered: root.selectWhere("skipped") }
                        Controls.MenuItem { text: "Select from here"; onTriggered: root.selectWhere("here") }
                        Controls.MenuItem { text: "Select added by me"; visible: root.hasOthers; height: visible ? implicitHeight : 0; onTriggered: root.selectWhere("mine") }
                        Controls.MenuItem { text: "Select added by others"; visible: root.hasOthers; height: visible ? implicitHeight : 0; onTriggered: root.selectWhere("others") }
                    }
                }
                Controls.ToolButton {
                    icon.name: "window-close"
                    text: "Clear selection"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: root.clearSelection()
                }
              }
            }
        }

        LyricsView {
            visible: root.tab === "lyrics"
            windowMode: true
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Kirigami.Units.largeSpacing
        }

        // ---- Roon's header: remaining + the clear link
        RowLayout {
            visible: root.tab === "queue"
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            Layout.topMargin: Kirigami.Units.smallSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 4
                text: root.headerText()
                elide: Text.ElideRight
            }
            Controls.Button {
                id: clearLink
                visible: !!root.qi.clearLabel
                flat: true
                text: root.qi.clearLabel || ""
                // Click and long press both ask the Core to clear what "auto" means now.
                onClicked: if (!clearHold.consumed) Roon.muse("clearQueueAuto")
                onPressed: clearHold.consumed = false
                ContextTrigger { id: clearHold; menuEnabled: false; alwaysConsume: true; onRequested: Roon.muse("clearQueueAuto") }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true; visible: root.tab === "queue" }

        Item {
            id: qarea
            visible: root.tab === "queue"
            Layout.fillWidth: true
            Layout.fillHeight: true

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: Roon.queue.count === 0
                icon.name: "view-media-playlist"
                text: "Nothing queued"
                explanation: "Go find something to play!"
            }

            ListView {
                id: list
                currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
                // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
                // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
                onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.top: previousHint.visible ? previousHint.bottom : parent.top   // the hint has its own row, never over a label
                clip: true
                model: root.entries
                Controls.ScrollBar.vertical: Controls.ScrollBar { id: vbar }
                // The rows end where a desktop scroll bar begins (a touch one is a thin overlay): the drag handles, the row
                // menus and the "Now playing" highlight sat under the bar.
                readonly property real barW: vbar.interactive && vbar.size < 1 ? vbar.width : 0
                property int dragFrom: -1
                property int dropOn: -1
                property real dragDy: 0
                interactive: dragFrom < 0
                function rowAt(i) { const e = root.entries[i]; return e && e.type === "row" ? e.row : null; }
                function dropIndexAt(yInList) {
                    let i = indexAt(width / 2, contentY + yInList);
                    if (i < 0)
                        i = yInList < 0 ? 0 : count - 1;
                    return i;
                }
                function currentRow() {
                    for (let i = 0; i < root.entries.length; i++) {
                        const r = rowAt(i);
                        if (r && r.current)
                            return i;
                    }
                    return -1;
                }
                function jumpToNow() {
                    const i = currentRow();
                    if (i < 0)
                        return;
                    autoPositioning = true;
                    positionViewAtIndex(Math.max(0, i - 1), ListView.Beginning);   // with its "Now playing" label
                    autoPositioning = false;
                }
                property bool userScrolled: false
                property bool autoPositioning: false
                property int nowRow: { root.entries; return currentRow(); }
                onMovementStarted: userScrolled = true
                onNowRowChanged: if (!userScrolled) Qt.callLater(jumpToNow)
                onCountChanged: if (!userScrolled) Qt.callLater(jumpToNow)
                onVisibleChanged: if (visible) Qt.callLater(() => { list.jumpToNow(); list.userScrolled = false; })
                Component.onCompleted: Qt.callLater(jumpToNow)

                delegate: Loader {
                    id: ld
                    required property var modelData
                    required property int index
                    width: ListView.view.width - list.barW
                    sourceComponent: modelData.type === "section" ? sectionComp : modelData.type === "skipped" ? skippedComp : rowComp
                    Component {
                        id: sectionComp
                        Kirigami.ListSectionHeader {
                            width: ld.width
                            text: ld.modelData.text
                        }
                    }
                    Component {
                        id: skippedComp
                        Controls.ItemDelegate {
                            width: ld.width
                            opacity: 0.75
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Kirigami.Icon {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                    Layout.preferredHeight: Layout.preferredWidth
                                    source: "media-skip-forward"
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: ld.modelData.count === 1 ? "1 skipped item" : ld.modelData.count + " skipped items"
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                Controls.Label {
                                    text: ld.modelData.open ? "Collapse" : "Expand"
                                    color: Kirigami.Theme.linkColor
                                }
                            }
                            onClicked: {
                                const e = Object.assign({}, root.expanded);
                                if (e[ld.modelData.key]) delete e[ld.modelData.key]; else e[ld.modelData.key] = true;
                                root.expanded = e;
                            }
                        }
                    }
                    Component {
                        id: rowComp
                        Controls.ItemDelegate {
                            id: row
                            readonly property var r: ld.modelData.row
                            readonly property string qid: String(r.id)
                            readonly property bool current: !!r.current
                            readonly property bool played: ld.modelData.kind === "played" || ld.modelData.kind === "skipped"
                            readonly property bool fromRadio: !!r.fromRadio
                            readonly property bool picked: root.isSelected(qid)
                            // Roon's third line: "Played <percent> by <profile> <when>", "Added by <profile>" when someone else queued it.
                            readonly property string third: {
                                const parts = [];
                                if (Number(r.playedPercent) > 0 && r.playedBy)
                                    parts.push("Played " + r.playedPercent + "% by " + r.playedBy + (r.lastPlayed ? " " + root.whenText(r.lastPlayed) : ""));
                                if (r.addedBy && r.addedBy !== root.myName)
                                    parts.push("Added by " + r.addedBy);
                                return parts.join(" · ");
                            }
                            width: ld.width
                            highlighted: current || picked
                            opacity: list.dragFrom === ld.index ? 0.85 : played ? 0.6 : 1
                            z: list.dragFrom === ld.index ? 10 : 0
                            transform: Translate { y: list.dragFrom === ld.index ? list.dragDy : 0 }
                            onPressed: hold.consumed = false
                            onClicked: {
                                if (hold.consumed)
                                    return;
                                if (root.selectedCount > 0)
                                    root.toggleSelected(row.qid);
                                else {
                                    // Roon's row menu: Play this now / Play from here / Remove.
                                    rowMenu.qid = row.qid;
                                    rowMenu.current = row.current;
                                    rowMenu.viewParts = !!row.r.viewParts;
                                    rowMenu.popup(row, Math.max(0, row.width - Kirigami.Units.gridUnit * 13), row.height);
                                }
                            }
                            readonly property color fg: highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                            readonly property color fg2: highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor

                            // Right click and long press select the row, as Roon's queue does.
                            ContextTrigger {
                                id: hold
                                menuEnabled: false
                                alwaysConsume: true
                                onRequested: root.toggleSelected(row.qid)
                            }

                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Controls.CheckBox {
                                    visible: root.selectedCount > 0
                                    checked: row.picked
                                    focusPolicy: Qt.NoFocus
                                    onClicked: root.toggleSelected(row.qid)
                                }
                                // The cover (dimmed when played); a tap goes to the album, the playing row shows its state.
                                CoverImage {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                                    Layout.preferredHeight: Kirigami.Units.iconSizes.large
                                    imageKey: row.r.image || ""
                                    requestSize: 120
                                    opacity: row.played ? 0.55 : 1
                                    Rectangle {
                                        anchors.fill: parent
                                        visible: row.current
                                        radius: Kirigami.Units.cornerRadius
                                        color: Qt.rgba(0, 0, 0, 0.45)
                                    }
                                    NowPlayingBars { anchors.centerIn: parent; visible: row.current && Roon.playing; color: "white" }
                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        visible: row.current && !Roon.playing
                                        width: Kirigami.Units.iconSizes.smallMedium
                                        height: width
                                        source: "media-playback-pause"
                                        color: "white"
                                    }
                                    TapHandler {
                                        enabled: root.selectedCount === 0
                                        onTapped: root.goAlbum(row.qid)
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Kirigami.Units.smallSpacing
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: row.r.title || ""
                                            elide: Text.ElideRight
                                            color: row.fg
                                        }
                                        Controls.Label {
                                            visible: row.r.available === false || !!row.r.corrupt
                                            text: row.r.available === false ? "Unavailable" : "Corrupt"
                                            font: Ui.smallFont
                                            color: Kirigami.Theme.negativeTextColor
                                        }
                                    }
                                    LinkLine {
                                        Layout.fillWidth: true
                                        visible: (row.r.artists || []).length > 0
                                        links: row.r.artists || []
                                        kind: "artist"
                                        font: Ui.smallFont
                                        maximumLineCount: 1
                                        elide: Text.ElideRight
                                        color: row.fg2
                                    }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        visible: (row.r.artists || []).length === 0
                                        text: row.r.artist || ""
                                        elide: Text.ElideRight
                                        font: Ui.smallFont
                                        color: row.fg2
                                    }
                                    QueueRowActs { visible: root.narrow; pane: root; rowItem: row }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Kirigami.Units.smallSpacing
                                        visible: row.third !== "" || row.fromRadio
                                        Kirigami.Icon {
                                            visible: row.fromRadio
                                            source: "radio"
                                            color: row.fg2
                                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                            Layout.preferredHeight: Kirigami.Units.iconSizes.small
                                        }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: row.third
                                            elide: Text.ElideRight
                                            font: Ui.smallFont
                                            color: row.fg2
                                        }
                                    }
                                }
                                Controls.ToolButton {
                                    padding: Kirigami.Units.smallSpacing
                                    visible: !!row.r.hasLyrics && root.selectedCount === 0
                                    icon.name: "view-media-lyrics"
                                    text: "View lyrics"
                                    display: root.phone || root.width < Kirigami.Units.gridUnit * 28 ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                                    icon.color: row.fg
                                    Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && display === Controls.AbstractButton.IconOnly)
                                    Controls.ToolTip.text: text
                                    onClicked: Roon.trackAction(String(row.r.trackOid), "lyrics")
                                }
                                Controls.Label {
                                    text: (Number(row.r.partCount) || 1) > 1 ? row.r.partCount + " parts" : Ui.formatTime(row.r.length)
                                    color: row.fg2
                                    font.features: { "tnum": 1 }
                                }
                                QueueRowActs { visible: !root.narrow; pane: root; rowItem: row }
                                Controls.ToolButton {
                                    padding: Kirigami.Units.smallSpacing
                                    visible: root.selectedCount === 0
                                    icon.name: "overflow-menu"
                                    text: "More"
                                    display: Controls.AbstractButton.IconOnly
                                    icon.color: row.fg
                                    onClicked: Router.window.openContextMenu("queue", row.qid, { context: "queue", title: row.r.title, subtitle: row.r.artist, image: row.r.image, current: row.current, trackOid: row.r.trackOid })
                                }
                                // The drag handle: with rows selected the whole selection moves (the pill counts them).
                                Item {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                    Layout.fillHeight: true
                                    Rectangle {
                                        visible: list.dragFrom === ld.index && root.selectedCount > 1 && row.picked
                                        anchors.right: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        implicitWidth: pill.implicitWidth + Kirigami.Units.largeSpacing
                                        implicitHeight: pill.implicitHeight + Kirigami.Units.smallSpacing
                                        width: implicitWidth
                                        height: implicitHeight
                                        radius: height / 2
                                        color: Kirigami.Theme.highlightColor
                                        Controls.Label { id: pill; anchors.centerIn: parent; text: root.selectedCount + " selected"; color: Kirigami.Theme.highlightedTextColor; font: Ui.smallFont }
                                    }
                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Kirigami.Units.iconSizes.small
                                        height: width
                                        visible: !row.current
                                        source: "handle-sort"
                                        color: row.fg2
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        anchors.margins: -Kirigami.Units.smallSpacing
                                        enabled: !row.current
                                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                        preventStealing: true
                                        property real startY: 0
                                        onPressed: mouse => {
                                            startY = mapToItem(list, mouse.x, mouse.y).y;
                                            list.dragDy = 0;
                                            list.dragFrom = ld.index;
                                            list.dropOn = ld.index;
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
                                            root.dropRows(from, to);
                                        }
                                        onCanceled: { list.dragFrom = -1; list.dragDy = 0; }
                                    }
                                }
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
                width: list.width - list.barW
                height: 2
                color: Kirigami.Theme.highlightColor
                y: target ? target.y - list.contentY + (list.dropOn > list.dragFrom ? target.height : 0) - 1 : 0
            }
            // Roon's hints: with played items above, "Scroll up to see previously queued items" (a click shows them);
            // after scrolling away, "Jump to played items" and "Jump to upcoming" (or back to the playing row).
            readonly property int playedCount: { root.entries; return Math.max(0, list.currentRow() - 1); }
            readonly property int firstShown: { list.contentY; return list.indexAt(list.width / 2, list.contentY + 4); }
            Controls.Button {
                id: previousHint
                z: 5
                visible: !list.userScrolled && qarea.playedCount > 0
                flat: true
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                text: "Scroll up to see previously queued items"
                font: Ui.smallFont
                onClicked: { list.userScrolled = true; list.positionViewAtBeginning(); }
            }
            RowLayout {
                z: 5
                visible: list.userScrolled && list.currentRow() >= 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing
                Controls.Button {
                    visible: qarea.playedCount > 0 && qarea.firstShown > 0
                    icon.name: "go-top"
                    text: "Jump to played items"
                    onClicked: list.positionViewAtBeginning()
                }
                Controls.Button {
                    icon.name: "go-jump"
                    text: qarea.firstShown >= 0 && qarea.firstShown < list.nowRow - 1 ? "Jump to upcoming" : "Jump to now playing"
                    onClicked: { list.userScrolled = false; list.jumpToNow(); }
                }
            }
        }

        // ---- Roon Radio's next pick (radioRecommendation): cover, title, artists; thumbs up adds it, thumbs down picks another.
        Kirigami.Separator { Layout.fillWidth: true; visible: recCard.visible }
        RowLayout {
            id: recCard
            readonly property var pick: root.rec.item || null
            visible: root.tab === "queue" && !!root.ri.running && !root.ri.channel && !!pick && !root.rec.loading
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                Layout.preferredHeight: Kirigami.Units.iconSizes.large
                imageKey: recCard.pick ? (recCard.pick.image || "") : ""
                requestSize: 120
                TapHandler { enabled: !!recCard.pick && !!recCard.pick.albumKey; onTapped: Router.go("album", String(recCard.pick.albumKey)) }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { Layout.fillWidth: true; text: recCard.pick ? (recCard.pick.workTitle || recCard.pick.title || "") : ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                Controls.Label { Layout.fillWidth: true; text: recCard.pick ? (recCard.pick.artist || "") : ""; color: Kirigami.Theme.disabledTextColor; elide: Text.ElideRight }
            }
            Controls.ToolButton {
                icon.name: "love"
                text: "Add to queue"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: {
                    Roon.muse("radioAddToQueue", { id: String(recCard.pick.id) });
                    if (Router.radioAlerts) Router.radioAlerts.showAdded(recCard.pick.workTitle || recCard.pick.title);
                }
            }
            Controls.ToolButton {
                icon.name: "dialog-cancel"
                text: "Pick another"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: {
                    const id = String(recCard.pick.id), t = recCard.pick.workTitle || recCard.pick.title;
                    Roon.muse("radioPickAnother", { id: id });
                    if (Router.radioAlerts) Router.radioAlerts.showFeedback(id, t);
                }
            }
        }
        // The card needs radioRecommendation {on} while it can show (RadioAlerts keeps it on for every asker).
        readonly property bool wantsRec: root.visible && root.tab === "queue" && !!root.ri.running && !root.ri.channel
        onWantsRecChanged: Router.radioWant(root.phone ? "queue-phone" : "queue-side", wantsRec)

        // ---- Roon Radio
        Kirigami.Separator { Layout.fillWidth: true; visible: root.tab === "queue" }
        ColumnLayout {
            id: radio
            visible: root.tab === "queue"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            readonly property bool running: !!root.ri.running && !root.ri.channel

            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    source: "radio"
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 4
                    text: radio.running ? (root.ri.paused ? "Paused" : (root.ri.seed || "Roon Radio")) : "Roon Radio"
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                // `visible: running && ...` read the indicator's own `running` (true by default), not the radio's.
                Controls.BusyIndicator {
                    visible: radio.running && root.ri.status === "loading"
                    running: visible
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                }
                Controls.ToolButton {
                    id: radioMore
                    visible: !!root.ri.supportsExplicitFilter || !!root.ri.supportsLibraryOnly || !!root.ri.debugId
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: radioMenu.popup(radioMore, radioMore.width - radioMenu.width, radioMore.height)
                    SheetMenu {
                        id: radioMenu
                        Controls.MenuItem {
                            visible: !!root.ri.supportsExplicitFilter
                            height: visible ? implicitHeight : 0
                            text: "Filter explicit content in Roon Radio"
                            checkable: true
                            checked: !!root.ri.explicitFilter
                            onTriggered: Roon.muse("setRadioExplicitFilter", { on: checked })
                        }
                        Controls.MenuItem {
                            visible: !!root.ri.supportsLibraryOnly
                            height: visible ? implicitHeight : 0
                            text: "Limit Roon Radio to library"
                            checkable: true
                            checked: !!root.ri.libraryOnly
                            onTriggered: Roon.muse("setRadioLibraryOnly", { on: checked })
                        }
                        Controls.MenuItem {
                            visible: !!root.ri.debugId
                            height: visible ? implicitHeight : 0
                            text: "Copy Roon Radio Debug ID"
                            icon.name: "edit-copy"
                            onTriggered: {
                                radioClip.text = root.ri.debugId || "";
                                radioClip.selectAll();
                                radioClip.copy();
                                if (Router.window) Router.window.showPassiveNotification("Copied to clipboard");
                            }
                        }
                    }
                    TextEdit { id: radioClip; visible: false }
                }
            }

            // idle
            Controls.Label {
                Layout.fillWidth: true
                visible: !radio.running
                text: root.ri.paused ? "Paused when loop is on" : "Automatically pick music based on your queue"
                wrapMode: Text.Wrap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            // Switching it off also ends a radio that runs (loomd sends Roon's "End" with it), so the switch stays.
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Controls.Switch {
                    id: autoSwitch
                    enabled: !root.ri.paused && !root.ri.channel
                    checked: !!root.ri.auto
                    onToggled: Roon.muse("radio", { on: checked })
                }
                Controls.Label {
                    text: autoSwitch.checked ? "Yes" : "No"
                    color: autoSwitch.enabled ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                }
            }

            // running
            RowLayout {
                Layout.fillWidth: true
                visible: radio.running && !!root.ri.supportsLibraryOnly
                spacing: Kirigami.Units.largeSpacing
                Controls.Switch {
                    id: libSwitch
                    checked: !!root.ri.libraryOnly
                    onToggled: Roon.muse("setRadioLibraryOnly", { on: checked })
                }
                Controls.Label {
                    Layout.fillWidth: true
                    text: "Limit Roon Radio to library"
                    wrapMode: Text.Wrap
                }
                Controls.Label { text: libSwitch.checked ? "Yes" : "No"; color: Kirigami.Theme.disabledTextColor }
            }
            // Roon has no End button: the radio stops when "Automatically pick music" is switched off or something else plays.
            Controls.Button {
                visible: radio.running && (root.rec.items || []).length >= 2
                flat: true
                icon.name: "view-media-equalizer"
                text: "Be the DJ"
                onClicked: { djLoader.active = true; djLoader.item.open(); }
            }
            Loader { id: djLoader; active: false; sourceComponent: BeTheDjDialog {} }
        }
    }
}
