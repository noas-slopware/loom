import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The docked side pane (M3 standard side sheet: pushes content, max 400) with
// the queue and the lyrics as two tabs of a connected button group.
// Queue: "N tracks remaining (m:ss)" with Roon's clear link, history above Now playing,
// consecutive skipped rows folded into one, Roon Radio at the bottom (docs/ipc-protocol.md,
// "Roon Radio and the queue"). Rows are an expressive segmented list. Right-click or a touch
// long press selects a row; the selection bar moves or removes the selected rows.
Rectangle {
    id: root
    property string tab: "queue"
    signal close
    signal tabSelected(string tab)
    signal toast(string text)
    // ⋯ menus: "queue" for a row, "queueAll" for the queue itself (TrackMenu.qml).
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    // "View parts..." of a row (Roon's parts view, shell/QueuePartsDialog.qml; Main owns it).
    signal viewParts(string id)
    signal openAlbum(string key)
    readonly property var zone: Roon.currentZone
    readonly property var qi: Roon.queueInfo || ({})
    readonly property var radio: Roon.radioInfo || ({})
    // Selected rows (id -> true) and folded skipped groups that are open (first id -> true).
    property var picked: ({})
    property var expanded: ({})
    readonly property int pickedCount: Object.keys(picked).length
    function togglePick(id) {
        const p = Object.assign({}, picked);
        if (p[id]) delete p[id]; else p[id] = true;
        picked = p;
    }
    function clearPicks() { picked = ({}); }
    // Ctrl+A / Ctrl+D while rows are selected: every row of the queue, or none.
    function pickAll() {
        const p = {};
        for (let i = 0; i < list.count; i++) { const r = list.model.get(i); if (r && r.id) p[r.id] = true; }
        picked = p;
    }
    Shortcut { sequence: "Ctrl+A"; enabled: root.pickedCount > 0 && root.visible; onActivated: root.pickAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.pickedCount > 0 && root.visible; onActivated: root.clearPicks() }
    // The selected ids in queue order (what Roon sends), without the playing row, which never moves.
    function pickedIds(skipCurrent) {
        const ids = [];
        for (let i = 0; i < list.count; i++) {
            const r = list.model.get(i);
            if (picked[r.id] && !(skipCurrent && r.current))
                ids.push(r.id);
        }
        return ids;
    }
    // Roon: "8 tracks remaining (30:47)" / "1 track remaining (3:20)" / "Nothing queued".
    readonly property string headerText: {
        if (qi.liveRadio)
            return "Live radio playing";
        const n = qi.trackCountRemaining || 0;
        if (n === 0)
            return "Nothing queued";
        return (n === 1 ? "1 track" : n + " tracks") + " remaining (" + Ui.formatTime(qi.lengthSecondsRemaining || 0) + ")";
    }
    // Screenshot hook: the click menu of the first upcoming row.
    function shotRowMenu() {
        for (let i = 0; i < list.count; i++) {
            const it = list.itemAtIndex(i);
            const r = list.model.get(i);
            if (it && r && !r.played && !r.current) { it.shotMenu(); return; }
        }
    }
    // Screenshot hook: pick an entry of the first upcoming row's click menu (the mock log shows the call).
    function shotRowAction(a) {
        for (let i = 0; i < list.count; i++) {
            const it = list.itemAtIndex(i);
            const r = list.model.get(i);
            if (it && r && !r.played && !r.current) { it.shotAction(a); return; }
        }
    }
    // Screenshot hook: row `from` held over row `to`, or dropped there.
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
    ClipboardHelper { id: clip }
    RadioFeedbackMenu { id: feedbackMenu }
    // Roon builds the radio's next pick only while a queue shows it (radioRecommendation {on}).
    readonly property bool wantsPick: visible && tab === "queue"
    onWantsPickChanged: if (wantsPick) Roon.muse("radioRecommendation", { on: true })   // the player bar keeps it on for its "Coming up" bar
    readonly property var rec: Roon.radioRecommendation || ({})
    // The profile in use: "Added by" and the selection rules compare against it.
    readonly property var meRow: (Roon.profiles || []).find(p => p.id === Roon.profileId)
    readonly property string me: meRow ? meRow.name || "" : ""
    function rowAt(i) { return list.model.get(i) || ({}); }
    // Roon's queue_menu_selection rules.
    function selectWhere(test) {
        const p = {};
        for (let i = 0; i < list.count; i++) { const r = rowAt(i); if (r.id && test(r, i)) p[r.id] = true; }
        picked = p;
    }
    function firstPickedIndex() { for (let i = 0; i < list.count; i++) if (picked[rowAt(i).id]) return i; return -1; }
    readonly property bool othersAdded: { for (let i = 0; i < list.count; i++) { const a = rowAt(i).addedBy; if (a && a !== me) return true; } return false; }
    function played(r) { return list.kindOf(r) === "played"; }
    // "Played 100% by Noa 2 hours ago": Roon's third queue line.
    function ago(iso) {
        if (!iso) return "";
        const s = (Date.now() - new Date(iso).getTime()) / 1000;
        if (!(s >= 0)) return "";
        if (s < 60) return "just now";
        if (s < 3600) { const m = Math.round(s / 60); return m === 1 ? "1 minute ago" : m + " minutes ago"; }
        if (s < 86400) { const h = Math.round(s / 3600); return h === 1 ? "1 hour ago" : h + " hours ago"; }
        const d = Math.round(s / 86400);
        return d === 1 ? "yesterday" : d + " days ago";
    }

    radius: Style.cornerRadiusL
    color: Ui.paneSurface
    clip: true
    // The width the pane opens to (Main animates `width` between 0 and this). The content is always laid out at
    // this width and slides in with the pane's edge: rows, header and lyrics never re-lay out on each frame of the
    // open / close animation.
    property real openWidth: width

    Item {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: Style.spacingM
        width: Math.max(0, root.openWidth - Style.spacingM * 2)

        // Tabs on the left, actions on the right. When the pane is too narrow for both, the
        // tabs drop their labels (icons + tooltipped names) instead of running under the actions.
        Item {
            id: head
            width: parent.width
            height: 48
            readonly property bool compact: tabsFull.width + Style.spacingS + actions.width > width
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
                LoomIconButton {
                    iconColor: iconFilled ? Style.primary : Style.onSurfaceVariant
                    visible: root.tab === "queue"
                    iconName: root.zone.loop === "loop_one" ? "repeat_one" : "repeat"
                    iconFilled: !!root.zone.loop && root.zone.loop !== "disabled"
                    tooltipText: root.zone.loop === "loop_one" ? "Loop one" : root.zone.loop === "loop" ? "Loop" : "Loop off"
                    onClicked: Roon.setLoop(root.zone.loop === "disabled" || !root.zone.loop ? "loop" : root.zone.loop === "loop" ? "loop_one" : "disabled")
                }
                LoomIconButton { iconColor: iconFilled ? Style.primary : Style.onSurfaceVariant; visible: root.tab === "queue"; iconName: "shuffle"; iconFilled: !!root.zone.shuffle; tooltipText: "Shuffle"; onClicked: Roon.setShuffle(!root.zone.shuffle) }
                LoomIconButton {
                    id: queueMore
                    visible: root.tab === "queue"
                    iconName: "more_vert"
                    tooltipText: "Queue"
                    onClicked: root.itemMenu("queueAll", "", queueMore, {})
                }
                LoomIconButton { iconName: "close"; tooltipText: "Close"; onClicked: root.close() }
            }
        }

        // Roon's lyrics window (win_queue_lyrics): "Lyrics for" the track, "on <album>", the text size,
        // the lyrics, the author / publisher byline and LyricFind's credit.
        property string lyricsSize: "normal"
        Column {
            id: lyricsHead
            visible: root.tab === "lyrics"
            anchors.top: head.bottom
            anchors.topMargin: Style.spacingS
            width: parent.width
            leftPadding: Style.spacingS
            spacing: 2
            Row {
                width: parent.width - Style.spacingS
                spacing: Style.spacingS
                LineText {
                    width: parent.width - sizeChoice.width - parent.spacing
                    text: "Lyrics for " + (Roon.nowPlaying.title || "")
                    font.pixelSize: Style.fontSizeLarge
                    font.weight: Style.fontWeightMedium
                    anchors.verticalCenter: parent.verticalCenter
                }
                // The text size: a tonal dropdown button with its menu, like the pages' sort buttons (widgets/SortButton.qml).
                LoomButton {
                    id: sizeChoice
                    readonly property var sizes: [{ value: "normal", label: "Normal text size" }, { value: "medium", label: "Large text size" }, { value: "big", label: "Extra-large text size" }]
                    variant: "tonal"
                    buttonHeight: Style.buttonHeightXS
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    text: (sizes.find(o => o.value === lyricsHead.parent.lyricsSize) || sizes[0]).label
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: sizeMenu.open()
                    ActionMenu {
                        id: sizeMenu
                        x: sizeChoice.width - width
                        y: sizeChoice.height + Style.spacingXS
                        items: sizeChoice.sizes.map(o => ({ text: o.label, action: o.value, checked: o.value === lyricsHead.parent.lyricsSize }))
                        onTriggered: a => lyricsHead.parent.lyricsSize = a
                    }
                    Accessible.role: Accessible.ComboBox
                }
            }
            LinkText {
                visible: !!Roon.nowPlayingInfo.albumTitle
                text: "on " + (Roon.nowPlayingInfo.albumTitle || "")
                color: Style.primary
                linkEnabled: !!Roon.nowPlayingInfo.albumKey
                onActivated: root.openAlbum(Roon.nowPlayingInfo.albumKey)
            }
        }
        LyricsView {
            visible: root.tab === "lyrics"
            anchors.top: lyricsHead.bottom
            anchors.topMargin: Style.spacingS
            anchors.bottom: lyricsFoot.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Style.spacingS
            anchors.rightMargin: Style.spacingS
            fontSize: parent.lyricsSize === "big" ? Style.fontSizeXXLarge : parent.lyricsSize === "medium" ? Style.fontSizeXLarge : Style.fontSizeLarge
        }
        Column {
            id: lyricsFoot
            visible: root.tab === "lyrics"
            anchors.bottom: parent.bottom
            width: parent.width
            leftPadding: Style.spacingS
            spacing: 2
            readonly property var credit: Roon.lyricsCredit || ({})
            LineText {
                visible: !!lyricsFoot.credit.author
                text: " - " + (lyricsFoot.credit.author || "") + (lyricsFoot.credit.publisher ? " (" + lyricsFoot.credit.publisher + ")" : "")
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
            }
            LineText {
                visible: !!lyricsFoot.credit.author || !!lyricsFoot.credit.trackOid
                text: "Lyrics Licensed & Provided by LyricFind"
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
            }
            LinkText {
                visible: !!lyricsFoot.credit.author || !!lyricsFoot.credit.trackOid
                text: "http://www.lyricfind.com"
                color: Style.primary
                font.pixelSize: Style.fontSizeSmall
                onActivated: Ui.openWeb("http://www.lyricfind.com")
            }
        }

        // "N tracks remaining (m:ss)" with the clear link; the selection bar takes its place
        // while rows are selected.
        Item {
            id: summary
            readonly property bool shown: root.tab === "queue" && root.pickedCount === 0
            visible: shown
            anchors.top: head.bottom
            anchors.topMargin: Style.spacingXS
            width: parent.width
            height: shown ? 40 : 0
            LineText {
                anchors.left: parent.left
                anchors.leftMargin: Style.spacingS
                anchors.right: root.qi.clearLabel ? clearLink.left : parent.right
                anchors.rightMargin: Style.spacingS
                anchors.verticalCenter: parent.verticalCenter
                text: root.headerText
                font.family: Style.displayFontFamily
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Style.fontSizeXLarge
            }
            // Click and long press both do what Roon's "auto" clear does; the Core decides what to drop.
            LineText {
                id: clearLink
                visible: !!root.qi.clearLabel
                anchors.right: parent.right
                anchors.rightMargin: Style.spacingS
                anchors.verticalCenter: parent.verticalCenter
                text: root.qi.clearLabel || ""
                color: Style.primary
                font.underline: clearMouse.containsMouse
                font.weight: Style.fontWeightMedium
                property bool held: false
                MouseArea {
                    id: clearMouse
                    anchors.fill: parent
                    anchors.margins: -Style.spacingS
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { if (clearLink.held) { clearLink.held = false; return; } Roon.muse("clearQueueAuto"); }
                    onPressAndHold: { clearLink.held = true; Roon.muse("clearQueueAuto"); }
                }
            }
        }
        Rectangle {
            id: selectionBar
            readonly property bool shown: root.tab === "queue" && root.pickedCount > 0
            visible: shown
            anchors.top: head.bottom
            anchors.topMargin: Style.spacingXS
            width: parent.width
            height: shown ? selCol.implicitHeight + Style.spacingS * 2 : 0
            radius: Style.cornerRadiusL
            color: Style.tertiaryContainer
            Column {
                id: selCol
                anchors.fill: parent
                anchors.margins: Style.spacingS
                spacing: Style.spacingXS
                Row {
                    spacing: Style.spacingS
                    LoomIconButton { iconName: "close"; tooltipText: "Clear selection"; buttonSize: 36; iconColor: Style.onTertiaryContainer; anchors.verticalCenter: parent.verticalCenter; onClicked: root.clearPicks() }
                    LineText { text: root.pickedCount + " selected"; color: Style.onTertiaryContainer; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                    // Roon's queue_menu_selection.
                    LoomIconButton {
                        id: selMore
                        iconName: "more_vert"; tooltipText: "Select"; buttonSize: 36; iconColor: Style.onTertiaryContainer
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: selMenu.open()
                        ActionMenu {
                            id: selMenu
                            y: selMore.height
                            items: [
                                { text: "Select all", icon: "select_all", action: "all" },
                                { text: "Select none", icon: "deselect", action: "none" },
                                { text: "Select played", icon: "history", action: "played" },
                                { text: "Select skipped", icon: "skip_next", action: "skipped" },
                                { text: "Select from here", icon: "vertical_align_bottom", action: "fromHere" }
                            ].concat(root.othersAdded ? [{ text: "Select added by me", icon: "person", action: "me" }, { text: "Select added by others", icon: "group", action: "others" }] : [])
                            onTriggered: a => {
                                const from = root.firstPickedIndex();
                                if (a === "all") root.pickAll();
                                else if (a === "none") root.clearPicks();
                                else if (a === "played") root.selectWhere(r => root.played(r));
                                else if (a === "skipped") root.selectWhere(r => list.kindOf(r) === "skipped");
                                else if (a === "fromHere") root.selectWhere((r, i) => i >= from);
                                else if (a === "me") root.selectWhere(r => !r.addedBy || r.addedBy === root.me);
                                else if (a === "others") root.selectWhere(r => !!r.addedBy && r.addedBy !== root.me);
                            }
                        }
                    }
                }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    LoomButton {
                        variant: "tonal"
                        iconName: "arrow_upward"
                        text: "Move to next"
                        buttonHeight: Style.buttonHeightXS
                        enabled: root.pickedIds(true).length > 0
                        onClicked: { Roon.muse("queueMoveTo", { ids: root.pickedIds(true), to: "next" }); root.clearPicks(); }
                    }
                    LoomButton {
                        variant: "tonal"
                        iconName: "arrow_downward"
                        text: "Move to end"
                        buttonHeight: Style.buttonHeightXS
                        enabled: root.pickedIds(true).length > 0
                        onClicked: { Roon.muse("queueMoveTo", { ids: root.pickedIds(true), to: "end" }); root.clearPicks(); }
                    }
                    LoomButton {
                        variant: "outlined"
                        iconName: "playlist_remove"
                        text: "Remove from queue"
                        buttonHeight: Style.buttonHeightXS
                        onClicked: { for (const id of root.pickedIds(false)) Roon.removeQueueItem(id); root.clearPicks(); }
                    }
                }
            }
        }

        LoomButton {
            id: jumpNow
            z: 5
            visible: list.visible && list.userScrolled
            anchors.horizontalCenter: list.horizontalCenter
            anchors.bottom: list.bottom
            anchors.bottomMargin: Style.spacingM
            variant: "tonal"
            iconName: "vertical_align_center"
            text: "Jump to now playing"
            buttonHeight: Style.buttonHeightXS
            onClicked: { list.userScrolled = false; list.jumpToNow(); }
        }
        EmptyState {
            visible: root.tab === "queue" && list.count === 0
            anchors.top: summary.shown ? summary.bottom : selectionBar.bottom
            anchors.topMargin: Style.spacingS
            width: parent.width
            icon: "queue_music"
            text: "Nothing queued"
            hint: "Go find something to play!"
        }
        DListView {
            id: list
            visible: root.tab === "queue" && count > 0
            anchors.top: summary.shown ? summary.bottom : selectionBar.bottom
            anchors.topMargin: Style.spacingS
            anchors.bottom: radioPanel.top
            anchors.bottomMargin: Style.spacingS
            width: parent.width
            clip: true
            model: Roon.queue
            spacing: 0   // each row brings its own gap: a folded one takes no room at all
            // Drag-to-reorder on the handle (Roon: drag a row; it lands before the row it's dropped on
            // when moving up, after it when moving down). No flicking while a row is held.
            property int dragFrom: -1
            property int dropOn: -1
            property real dragDy: 0
            interactive: dragFrom < 0
            // Which rows are skipped, and where each run of them starts: index -> {first, count, key}.
            property var skipGroups: ({})
            function kindOf(r) { return r.kind || (r.current ? "now" : r.played ? "played" : "upcoming"); }
            function recompute() {
                const g = {};
                const n = model.count;
                let i = 0;
                while (i < n) {
                    if (kindOf(model.get(i)) === "skipped") {
                        let j = i;
                        while (j + 1 < n && kindOf(model.get(j + 1)) === "skipped")
                            j++;
                        for (let k = i; k <= j; k++)
                            g[k] = { first: k === i, count: j - i + 1, key: model.get(i).id };
                        i = j + 1;
                    } else {
                        i++;
                    }
                }
                skipGroups = g;
            }
            Component.onCompleted: { recompute(); }
            Connections {
                target: list.model
                function onModelReset() { Qt.callLater(list.recompute); }
                function onRowsInserted() { Qt.callLater(list.recompute); }
                function onRowsRemoved() { Qt.callLater(list.recompute); }
                function onDataChanged() { Qt.callLater(list.recompute); }
                function onLayoutChanged() { Qt.callLater(list.recompute); }
            }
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
            function jumpToNow() {
                const i = currentRow();
                if (i < 0)
                    return;
                autoPositioning = true;
                positionViewAtIndex(i, ListView.Beginning);
                returnToBounds();   // a queue shorter than the pane has nothing below to scroll into view
                autoPositioning = false;
            }
            // Any scroll the user makes (drag, flick, wheel) stops the automatic
            // positioning until they press "Jump to now playing" or reopen the queue.
            property bool userScrolled: false
            property bool autoPositioning: false
            property int nowRow: currentRow()
            // Rows update in place (RowModel diff), so only scrolling moves contentY; any move we
            // didn't make ourselves is the user's.
            onContentYChanged: if (!autoPositioning && visible && count > 0) userScrolled = true
            onNowRowChanged: if (!userScrolled) Qt.callLater(jumpToNow)   // the next track starts
            // Reopening the queue shows the playing track again. The list already goes there as it hides, so the rows
            // the open queue shows are made while nothing animates; on show it only catches up with a track that
            // started while it was hidden.
            onVisibleChanged: {
                if (visible)
                    Qt.callLater(() => { list.jumpToNow(); list.userScrolled = false; });
                else {
                    userScrolled = false;
                    jumpToNow();
                }
            }

            // Roon's three blocks: what was played (skipped runs folded inside it), the playing track on its own, what is upcoming.
            function groupOf(r) {
                const k = kindOf(r);
                return k === "played" || k === "skipped" ? "played" : k === "now" ? "now" : "upcoming";
            }
            function groupTitle(g) { return g === "played" ? "Played" : g === "now" ? "Now playing" : "Upcoming"; }

            delegate: Column {
                id: cell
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
                readonly property var rowData: list.model.get(index)
                readonly property string kind: list.kindOf(rowData)
                readonly property var grp: kind === "skipped" ? list.skipGroups[index] : undefined
                readonly property bool folded: kind === "skipped" && !!grp && !root.expanded[grp.key]
                readonly property var prev: list.model.get(index - 1)
                readonly property var next: list.model.get(index + 1)
                readonly property bool thumbed: !!rowData.thumbsUp || kind === "thumbsUp"
                readonly property string block: list.groupOf(rowData)
                readonly property bool blockFirst: index === 0 || list.groupOf(prev) !== block
                readonly property bool blockLast: index === list.count - 1 || list.groupOf(next) !== block
                // What the row shows. Sizes and anchors use these, never the items' effective `visible`: that is false for
                // every row while the pane is closed, and rows of no height made the list build every row of the queue
                // while closed and lay them all out again on each open.
                readonly property bool foldHead: kind === "skipped" && !!grp && grp.first
                readonly property bool thumbs: fromRadio && !!root.radio.supportsFeedback
                readonly property bool lyricsShown: !!rowData.hasLyrics && !thumbs
                readonly property bool heartShown: !!trackOid
                width: list.width
                spacing: 2
                bottomPadding: folded && !foldHead && !blockFirst ? 0 : 2
                function shotMenu() { rowMenu.get().openFor(row, cell.index, cell.id, cell.current); }
                function shotAction(a) { rowMenu.get().itemId = cell.id; rowMenu.item.triggered(a); }

                // The block's heading (Played / Now playing / Upcoming).
                LineText {
                    visible: cell.blockFirst
                    width: parent.width
                    height: cell.blockFirst ? 36 : 0
                    text: list.groupTitle(cell.block)
                    leftPadding: Style.spacingS
                    verticalAlignment: Text.AlignBottom
                    bottomPadding: Style.spacingXS
                    color: Style.onSurfaceVariant
                    font.pixelSize: Style.fontSizeSmall
                    font.weight: Style.fontWeightMedium
                }

                // The fold: "N skipped items" with Expand / Collapse, above the first skipped row.
                ListRow {
                    visible: cell.foldHead
                    width: parent.width
                    height: cell.foldHead ? 48 : 0
                    first: true
                    last: cell.folded
                    onClicked: { const e = Object.assign({}, root.expanded); if (e[cell.grp.key]) delete e[cell.grp.key]; else e[cell.grp.key] = true; root.expanded = e; }
                    DIcon { id: skIcon; size: Style.iconSize; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter; name: "skip_next" }
                    LineText {
                        anchors.left: skIcon.right
                        anchors.leftMargin: Style.spacingM
                        anchors.right: skToggle.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: cell.grp ? (cell.grp.count === 1 ? "1 skipped item" : cell.grp.count + " skipped items") : ""
                        color: Style.onSurfaceVariant
                    }
                    LineText {
                        id: skToggle
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: cell.folded ? "Expand" : "Collapse"
                        color: Style.primary
                        font.weight: Style.fontWeightMedium
                    }
                }
                ListRow {
                    id: row
                    visible: !cell.folded
                    width: parent.width
                    height: !cell.folded ? ((cell.rowData.playedPercent || 0) > 0 && cell.rowData.playedBy ? 78 : 64) : 0
                    first: cell.blockFirst
                    last: cell.blockLast
                    selected: cell.current
                    readonly property bool held: list.dragFrom === cell.index
                    readonly property bool picked: !!root.picked[cell.id]
                    opacity: held ? 1 : cell.kind === "skipped" ? 0.45 : cell.played ? 0.6 : 1
                    restColor: held ? Style.chipSurfaceNested : picked ? Style.tertiaryContainer : Style.hostChipSurface
                    // With a selection going, a click picks or unpicks (as on a phone); otherwise it opens Roon's row menu
                    // (menu_queue_row): Play this now, Play from here, Remove.
                    onClicked: { if (root.pickedCount > 0) root.togglePick(cell.id); else rowMenu.get().openFor(row, cell.index, cell.id, cell.current); }
                    // Right-click / long press selects the row (Roon's selection bar).
                    onContextRequested: root.togglePick(cell.id)
                    // Roon: a double tap flips the heart.
                    onDoubleClicked: if (cell.trackOid) Roon.trackAction(cell.trackOid, cell.rowData.favorite ? "unfavorite" : "favorite")
                    // The held row follows the pointer above the others.
                    z: list.dragFrom === cell.index ? 10 : 0
                    transform: Translate { y: list.dragFrom === cell.index ? list.dragDy : 0 }

                    // Roon's queue_drag_count_pill on the held row of a multi-drag.
                    Rectangle {
                        visible: row.held && row.picked && root.pickedCount > 1
                        z: 3
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.topMargin: -Style.spacingXS
                        width: pillText.implicitWidth + Style.spacingM * 2
                        height: 22
                        radius: 11
                        color: Style.primary
                        LineText { id: pillText; anchors.centerIn: parent; text: root.pickedCount + " selected"; color: Style.onPrimary; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium }
                    }
                    DIcon {
                        id: pickMark
                        size: Style.iconSize
                        visible: row.picked
                        anchors.verticalCenter: parent.verticalCenter
                        name: "check_circle"
                        filled: true
                        color: Style.onTertiaryContainer
                        z: 2
                    }
                    CoverArt {
                        id: thumb
                        width: 44
                        height: 44
                        anchors.left: row.picked ? pickMark.right : parent.left
                        anchors.leftMargin: row.picked ? Style.spacingS : 0
                        anchors.verticalCenter: parent.verticalCenter
                        imageKey: cell.image
                        requestSize: 100
                        radius: Style.cornerRadiusS
                        Rectangle { anchors.fill: parent; visible: cell.current; radius: Style.cornerRadiusS; color: Style.withAlpha(Style.secondaryContainer, 0.8) }
                        NowPlayingBars { anchors.centerIn: parent; visible: cell.current; color: Style.onSecondaryContainer }
                    }
                    Column {
                        anchors.left: thumb.right
                        anchors.leftMargin: Style.spacingM
                        anchors.right: cell.lyricsShown ? lyricsBtn.left : cell.heartShown ? heart.left : cell.thumbs ? thumbDownBtn.left : len.left
                        anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        // The title, then Roon's red "Unavailable" / "Corrupt" after it.
                        Row {
                            width: parent.width
                            spacing: Style.spacingXS
                            LineText { width: Math.min(implicitWidth, parent.width - (flag.text !== "" ? flag.implicitWidth + Style.spacingXS : 0)); text: cell.title; font.weight: Style.fontWeightMedium; color: cell.current ? Style.onSecondaryContainer : row.picked ? Style.onTertiaryContainer : Style.onSurface }
                            LineText {
                                id: flag
                                visible: text !== ""
                                text: cell.rowData.available === false ? "Unavailable" : cell.rowData.corrupt ? "Corrupt" : ""
                                color: Style.error
                                font.pixelSize: Style.fontSizeSmall
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        LineText {
                            width: parent.width
                            readonly property string who: cell.fromRadio ? "Roon Radio" : (cell.addedBy && cell.addedBy !== root.me ? "Added by " + cell.addedBy : "")
                            readonly property string baseSub: cell.current ? "Now playing · " + cell.artist : cell.artist
                            text: who ? baseSub + " · " + who : baseSub
                            font.pixelSize: Style.fontSizeSmall
                            color: cell.current ? Style.onSecondaryContainer : row.picked ? Style.onTertiaryContainer : Style.onSurfaceVariant
                        }
                        LineText {
                            width: parent.width
                            visible: text !== ""
                            text: (cell.rowData.playedPercent || 0) > 0 && cell.rowData.playedBy
                                  ? "Played " + Math.round(cell.rowData.playedPercent) + "% by " + cell.rowData.playedBy + (cell.rowData.lastPlayed ? " " + root.ago(cell.rowData.lastPlayed) : "") : ""
                            font.pixelSize: Style.fontSizeSmall
                            color: Style.onSurfaceVariant
                        }
                    }
                    // Roon's "View lyrics" (queue.row_lyrics) and the heart (queue.row_favorite).
                    LoomIconButton {
                        id: lyricsBtn
                        visible: cell.lyricsShown
                        anchors.right: heart.left
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "lyrics"
                        buttonSize: 32
                        iconSize: Style.iconSizeMedium
                        iconColor: Style.onSurfaceVariant
                        tooltipText: "View lyrics"
                        onClicked: Roon.trackAction(cell.trackOid, "lyrics")
                    }
                    LoomIconButton {
                        id: heart
                        visible: cell.heartShown
                        anchors.right: cell.thumbs ? thumbDownBtn.left : len.left
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "favorite"
                        iconFilled: !!cell.rowData.favorite
                        iconColor: cell.rowData.favorite ? Style.primary : Style.onSurfaceVariant
                        buttonSize: 32
                        iconSize: Style.iconSizeMedium
                        tooltipText: cell.rowData.favorite ? "Remove from favorites" : "Add to favorites"
                        onClicked: Roon.trackAction(cell.trackOid, cell.rowData.favorite ? "unfavorite" : "favorite")
                    }
                    // Roon Radio's feedback: a thumbs down opens Roon's reasons, a thumbs up is a call per tap (the Core says what is set).
                    LoomIconButton {
                        id: thumbDownBtn
                        visible: cell.thumbs
                        anchors.right: thumbBtn.left
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "thumb_down"
                        iconColor: Style.onSurfaceVariant
                        buttonSize: 32
                        iconSize: Style.iconSizeMedium
                        tooltipText: "Thumbs down"
                        onClicked: { Roon.muse("radioThumbDown", { id: cell.id }); radioAlerts.thumbDown({ id: cell.id, title: cell.title }); }
                    }
                    LoomIconButton {
                        id: thumbBtn
                        visible: cell.thumbs
                        anchors.right: len.left
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "thumb_up"
                        iconFilled: cell.thumbed
                        iconColor: cell.thumbed ? Style.primary : Style.onSurfaceVariant
                        buttonSize: 32
                        iconSize: Style.iconSizeMedium
                        tooltipText: cell.thumbed ? "Remove thumbs up" : "Thumbs up"
                        onClicked: Roon.muse("radioThumb", { id: cell.id, up: !cell.thumbed })
                    }
                    LineText {
                        id: len
                        anchors.right: rowMore.left
                        anchors.rightMargin: Style.spacingXS
                        anchors.verticalCenter: parent.verticalCenter
                        text: Ui.formatTime(cell.length)
                        font.pixelSize: Style.fontSizeSmall
                        color: Style.onSurfaceVariant
                    }
                    LoomIconButton {
                        id: rowMore
                        anchors.right: handle.left
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "more_horiz"
                        tooltipText: "More"
                        onClicked: root.itemMenu("queue", cell.id, rowMore, { title: cell.title, subtitle: cell.artist, image: cell.image, current: cell.current, trackOid: cell.trackOid })
                    }
                    Item {
                        id: handle
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: Style.iconSizeMedium
                        height: parent.height
                        DIcon {
                            anchors.centerIn: parent
                            // The playing track stays where it is (Roon's planner refuses to move it).
                            visible: cell.fromRadio || !cell.current
                            name: cell.fromRadio ? "radio" : "drag_indicator"
                            size: Style.iconSizeMedium
                            color: dragArea.pressed ? Style.primary : Style.onSurfaceVariant
                        }
                        // Its own press area: a press here never reaches the row (which would play from here).
                        MouseArea {
                            id: dragArea
                            anchors.fill: parent
                            anchors.margins: -Style.spacingXS
                            enabled: !cell.fromRadio && !cell.current
                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                            preventStealing: true
                            property real startY: 0
                            onPressed: mouse => {
                                startY = mapToItem(list, mouse.x, mouse.y).y;
                                list.dragDy = 0;
                                list.dragFrom = cell.index;
                                list.dropOn = cell.index;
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
                                // A selected row carries the whole selection (Roon's multi-drag: queueMoveItems).
                                if (from >= 0 && to >= 0 && to !== from && root.picked[list.model.get(from).id] && root.pickedCount > 1) {
                                    Roon.muse("queueMoveItems", { ids: root.pickedIds(true), where: to > from ? "after" : "before", relativeTo: list.model.get(to).id });
                                    root.clearPicks();
                                } else if (from >= 0 && to >= 0 && to !== from)
                                    Roon.moveQueueItem(list.model.get(from).id, list.model.get(to).id);
                            }
                            onCanceled: { list.dragFrom = -1; list.dragDy = 0; }
                        }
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
            color: Style.primary
            y: target ? list.y + target.y - list.contentY + (list.dropOn > list.dragFrom ? target.height + 1 : -1) - height / 2 : 0
        }

        // Roon Radio's alerts over the bottom of the queue (the feedback popup, "ADDED TO QUEUE").
        RadioAlerts {
            id: radioAlerts
            z: 20
            width: parent.width
            anchors.bottom: radioPanel.top
            anchors.bottomMargin: Style.spacingS
            onOpenQueue: root.tabSelected("queue")
        }
        Lazy { id: djDialog; BeTheDjDialog { onOpenAlbum: key => root.openAlbum(key) } }

        // --- Roon Radio -----------------------------------------------------------------------
        // Idle: the switch that keeps the music going from the queue. Running: what it plays from,
        // the library limit and End.
        Rectangle {
            id: radioPanel
            visible: root.tab === "queue"
            anchors.bottom: parent.bottom
            width: parent.width
            height: root.tab === "queue" ? radioCol.implicitHeight + Style.spacingM * 2 : 0
            radius: Style.cornerRadiusL
            color: Style.hostSurface
            Column {
                id: radioCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Style.spacingM
                spacing: Style.spacingS
                Item {
                    width: parent.width
                    height: 40
                    DIcon { id: radioIcon; size: Style.iconSize; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter; name: "radio" }
                    LineText {
                        anchors.left: radioIcon.right
                        anchors.leftMargin: Style.spacingM
                        anchors.right: busy.loading ? busy.left : radioMore.left
                        anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.radio.running ? (root.radio.seed || "Roon Radio") : "Roon Radio"
                        font.family: Style.displayFontFamily
                        font.weight: Ui.displayWeight(text)
                        font.pixelSize: Style.fontSizeLarge
                    }
                    DLoadingIndicator {
                        id: busy
                        readonly property bool loading: root.radio.status === "loading" || !!root.radio.recomputing
                        visible: loading
                        running: visible
                        size: 28
                        anchors.right: radioMore.left
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    LoomIconButton {
                        id: radioMore
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "more_vert"
                        tooltipText: "More"
                        onClicked: radioMenu.open()
                        ActionMenu {
                            id: radioMenu
                            y: parent.height + 2
                            x: parent.width - width
                            items: {
                                const l = [];
                                if (root.radio.supportsExplicitFilter)
                                    l.push({ text: "Filter explicit content in Roon Radio", toggle: true, checked: !!root.radio.explicitFilter, action: "explicit" });
                                if (root.radio.supportsLibraryOnly)
                                    l.push({ text: "Limit Roon Radio to library", toggle: true, checked: !!root.radio.libraryOnly, action: "library" });
                                if (root.radio.debugId)
                                    l.push({ text: "Copy Roon Radio Debug ID", icon: "content_copy", action: "debug" });
                                return l;
                            }
                            onTriggered: a => {
                                if (a === "explicit") Roon.muse("setRadioExplicitFilter", { on: !root.radio.explicitFilter });
                                else if (a === "library") Roon.muse("setRadioLibraryOnly", { on: !root.radio.libraryOnly });
                                else if (a === "debug") { clip.copy(root.radio.debugId || ""); root.toast("Copied to clipboard."); }
                            }
                        }
                    }
                }
                // Idle
                LineText {
                    visible: !root.radio.running
                    width: parent.width
                    text: root.radio.paused ? "Paused when loop is on" : "Automatically pick music based on your queue"
                    color: Style.onSurfaceVariant
                    font.pixelSize: Style.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                Row {
                    visible: !root.radio.running
                    spacing: Style.spacingM
                    DToggle {
                        enabled: !root.radio.paused
                        opacity: enabled ? 1 : 0.5
                        checked: !!root.radio.auto
                        onToggled: on => Roon.setRadio(on)
                    }
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: root.radio.auto ? "Yes" : "No" }
                }
                // Running
                Item {
                    visible: !!root.radio.running && !!root.radio.supportsLibraryOnly
                    width: parent.width
                    height: 48
                    LineText { anchors.left: parent.left; anchors.right: libSw.left; anchors.rightMargin: Style.spacingS; anchors.verticalCenter: parent.verticalCenter; text: "Limit Roon Radio to library"; elide: Text.ElideRight }
                    Row {
                        id: libSw
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.spacingS
                        LineText { anchors.verticalCenter: parent.verticalCenter; text: root.radio.libraryOnly ? "Yes" : "No" }
                        DToggle { checked: !!root.radio.libraryOnly; onToggled: on => Roon.muse("setRadioLibraryOnly", { on: on }) }
                    }
                }
                // Roon Radio's next pick (queue.radio_recommendation_*): cover to its album, thumbs up adds it,
                // thumbs down picks another and asks why. Hidden while the pick loads.
                Rectangle {
                    readonly property var it: root.rec.item || null
                    visible: !!root.radio.running && !!it && !root.rec.loading
                    width: parent.width
                    height: 64
                    radius: Style.cornerRadiusM
                    color: Style.chipSurfaceNested
                    CoverArt {
                        id: recCover
                        x: Style.spacingS
                        width: 48; height: 48
                        anchors.verticalCenter: parent.verticalCenter
                        imageKey: parent.it ? parent.it.image || "" : ""
                        radius: Style.cornerRadiusS
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; enabled: !!parent.parent.it && !!parent.parent.it.albumKey; onClicked: root.openAlbum(parent.parent.it.albumKey) }
                    }
                    Column {
                        anchors.left: recCover.right
                        anchors.leftMargin: Style.spacingM
                        anchors.right: recUp.left
                        anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: parent.parent.it ? (parent.parent.it.workTitle || parent.parent.it.title) : ""; font.weight: Style.fontWeightBold }
                        LineText { width: parent.width; text: parent.parent.it ? parent.parent.it.artist || "" : ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    }
                    LoomIconButton {
                        id: recUp
                        anchors.right: recDown.left
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "thumb_up"; buttonSize: 32; iconSize: Style.iconSizeMedium; tooltipText: "Add to queue"
                        onClicked: { const it = parent.it; Roon.muse("radioAddToQueue", { id: it.id }); radioAlerts.addedToQueue(it.workTitle || it.title); }
                    }
                    LoomIconButton {
                        id: recDown
                        anchors.right: parent.right
                        anchors.rightMargin: Style.spacingXS
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "thumb_down"; buttonSize: 32; iconSize: Style.iconSizeMedium; tooltipText: "Pick another"
                        onClicked: { const it = parent.it; Roon.muse("radioPickAnother", { id: it.id }); radioAlerts.thumbDown(it); }
                    }
                }
                Row {
                    spacing: Style.spacingS
                    LoomButton {
                        visible: !!root.radio.running
                        variant: "tonal"
                        text: "End"
                        iconName: "stop"
                        buttonHeight: Style.buttonHeightXS
                        onClicked: Roon.muse("endRadio")
                    }
                    LoomButton {
                        visible: !!root.radio.running && (root.rec.items || []).length >= 2
                        variant: "text"
                        text: "Be the DJ"
                        iconName: "compare_arrows"
                        buttonHeight: Style.buttonHeightXS
                        onClicked: djDialog.get().open()
                    }
                }
            }
        }
    }
    // One menu for every row: it opens at the row that asked.
    Lazy {
        id: rowMenu
        ActionMenu {
            property string itemId: ""
            property bool isNow: false
            // Read when the menu opens: a row's Performance can land after the row did, and the queue model only fills the
            // roles it knows, so the flag comes from the row's own map.
            property bool hasParts: false
            function openFor(row, index, id, now) {
                parent = row;
                itemId = id;
                isNow = now;
                const r = Roon.queue.get(index);
                hasParts = !!(r && r.viewParts);
                x = Math.max(Style.spacingS, row.width - Style.spacingL * 2 - implicitWidth);
                y = row.height - Style.spacingS;
                open();
            }
            items: {
                const l = [];
                if (!isNow)
                    l.push({ text: "Play this now", icon: "play_arrow", action: "playNow" });
                l.push({ text: "Play from here", icon: "playlist_play", action: "playFromHere" });
                l.push({ text: "Remove", icon: "playlist_remove", action: "remove" });
                if (hasParts)
                    l.push({ text: "View parts...", icon: "view_list", action: "viewParts" });
                return l;
            }
            onTriggered: a => { if (a === "viewParts") root.viewParts(itemId); else Roon.itemAction("queue", itemId, a, {}); }
        }
    }
}
