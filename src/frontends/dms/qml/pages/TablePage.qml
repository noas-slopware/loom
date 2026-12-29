import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's table browsers (My Tracks [N5c], Compositions [N5b]): no sort dropdown, the column
// headers sort. The active header is in the accent colour with ▲/▼; clicking it again flips the
// direction, another header starts ascending; "#" doesn't sort. Remembered per page (Roon.sorts).
// columns: [{role, title, sort ("" = not sortable), width (px) | flex, art (cover + text), tnum}]
Item {
    id: root
    property var rows: null
    property string title
    // Roon's count "N of M <noun>" while the browser's view is narrowed (M: the library's count); -1 = no total.
    property int totalCount: -1
    readonly property var narrowView: Roon.browserViews[browserPage] || ({})
    readonly property bool narrowed: !!narrowView.filter || !!narrowView.favorites || (narrowView.focus || []).length > 0
                                     || Object.keys(narrowView.columns || {}).some(k => !!(narrowView.columns || {})[k])
    // A line under the count (Compositions' classical switch).
    property Component titleExtra: null
    property string noun
    property string sortPage
    // The library browser behind the table (tracks | works): its toolbar (Play now split, Focus, heart, chips) and the
    // per-column text filters live in Roon.browserViews[browserPage]. "" = a plain table.
    property string browserPage: ""
    property bool smartPlaylist: false
    readonly property var colFilters: (Roon.browserViews[browserPage] || ({})).columns || ({})
    // A column with `filterKey` has Roon's search icon in its header (the view's `columns` member).
    function setColumnFilter(key, text) {
        const v = Object.assign({}, Roon.browserViews[browserPage] || ({}));
        const c = Object.assign({}, v.columns || ({}));
        if (text === "") delete c[key]; else c[key] = text;
        v.columns = c;
        Roon.setBrowserView(browserPage, v);
    }
    function barItem() { return list.headerItem ? list.headerItem.browserBar : null; }
    // The page's own "/" (the first searchable column) and Ctrl+G (Focus).
    // Type to jump (shell/ShellA.qml): the row loomd's browserJump found.
    function jumpToIndex(i) { list.positionViewAtIndex(i, ListView.Beginning); }
    function focusFilter() {
        const c = root.activeColumns.find(x => !!x.filterKey);
        if (c) root.searchOpen = c.filterKey;
    }
    function toggleFocus() { const b = barItem(); if (b && root.browserPage !== "") b.toggleFocus(); }
    property string searchOpen: ""
    // Screenshot hooks (Main.showPage): a column's text filter, every extra column on.
    function shotColumnFilter(key, text) { root.searchOpen = key; root.setColumnFilter(key, text); }
    function shotColumns() { for (const c of root.extraColumns) if ((root.colPrefs.on || []).indexOf(c.role) < 0) root.toggleColumn(c.role, true); }
    function shotFocus() { const b = barItem(); if (b) b.shotFocus(); }
    function shotApply(c, v) { const b = barItem(); if (b) b.shotApply(c, v); }
    function shotMore(c) { const b = barItem(); if (b) b.shotMore(c); }
    property var columns: []          // the page's default columns
    // Roon's column chooser (the gear): `extraColumns` are off by default, the defaults can be switched off, "Restore defaults"
    // puts it all back. Remembered per page. Same shape as `columns`; a column's `join: "name"` joins a list of {name}.
    property var extraColumns: []
    // Selection ("Select", Ctrl+click): rows with a checkbox; the bar is loomd's `selectionBar` for this surface. selectRole names a
    // row ("oid"); a page that sets it also sets selSurface / selKind / selPage / selContext (Roon's GMS type, the rows' kind, the
    // browser query Select all runs on, the ⋯ menu's hint.context).
    property string selectRole: ""
    property string selSurface: ""
    property string selKind: ""
    property string selPage: ""
    property string selContext: "grid"
    readonly property alias sel: tableSel
    readonly property bool selecting: tableSel.active
    SelectionState { id: tableSel; surface: root.selSurface; kind: root.selKind; page: root.selPage; context: root.selContext }
    function toggleSelected(row) { const k = row ? row[selectRole] : ""; if (k) tableSel.toggle(String(k), row); }
    function closeSelection() { tableSel.close(); }
    function shotPick(n) { tableSel.begin(); for (let i = 0; i < n && rows && i < rows.count; i++) root.toggleSelected(rows.get(i)); }
    Settings { id: colStore; category: "tablecols-" + root.sortPage; property string json: "{}" }
    readonly property var colPrefs: { try { return JSON.parse(colStore.json) || ({}); } catch (e) { return ({}); } }
    readonly property var chosenColumns: root.columns.filter(c => (root.colPrefs.off || []).indexOf(c.role) < 0)
        .concat(root.extraColumns.filter(c => (root.colPrefs.on || []).indexOf(c.role) >= 0))
    // Compact windows show the same columns and scroll the table sideways, so the column chooser,
    // sort and the per-column search all stay reachable.
    readonly property var activeColumns: chosenColumns
    function toggleColumn(role, isExtra) {
        const p = { off: (colPrefs.off || []).slice(), on: (colPrefs.on || []).slice(), w: colPrefs.w || ({}) };
        const list = isExtra ? p.on : p.off, at = list.indexOf(role);
        if (at >= 0) list.splice(at, 1); else list.push(role);
        colStore.json = JSON.stringify(p);
    }
    function cellText(row, col) {
        const v = row[col.role];
        // A list role reaches QML as a list wrapper, not a JS array.
        if (v && typeof v === "object" && typeof v.length === "number") {
            const out = [];
            for (let i = 0; i < v.length; i++) out.push(col.join ? v[i][col.join] : v[i]);
            return out.join(", ");
        }
        return v === undefined || v === null ? "" : String(v);
    }
    // Roon's row heart (set_favorite) and the links of a row's artists, composers and album: the page answers.
    signal heartClicked(var row)
    signal linkActivated(string kind, string key)
    // Resizable columns (matter_spreadsheet_header_drag_handle): a width the user dragged, remembered per page next to the
    // column choice; "Restore defaults" clears it. While a handle is dragged liveRole / liveWidth carry the width.
    property string liveRole: ""
    property real liveWidth: 0
    function colW(c) {
        if (c.role === liveRole && liveWidth > 0) return liveWidth;
        const w = (colPrefs.w || ({}))[c.role];
        return w > 0 ? w : (c.width || 0);
    }
    function saveWidth(role, w) {
        const p = { off: (colPrefs.off || []).slice(), on: (colPrefs.on || []).slice(), w: Object.assign({}, colPrefs.w || {}) };
        p.w[role] = Math.round(w);
        colStore.json = JSON.stringify(p);
    }
    property bool showMore: false
    property string placeholderIcon: "music_note"
    signal activated(var row)
    signal moreRequested(var row, var anchorItem)

    readonly property real margin: Style.spacingXL
    readonly property var sort: Roon.sorts[sortPage] || ({})
    readonly property real moreWidth: (showMore ? 40 + Style.spacingS : 0) + (selecting ? 44 : 0)
    // The least width of a column with a cover (the title): 260, and on a phone what is left before the pinned ⋯, so the
    // heart at the column's end stays clear of it.
    readonly property real artMin: {
        if (!Ui.compact) return 260;
        let before = 0;
        for (const c of root.activeColumns) { if (c.art) break; before += (root.colW(c) || 120) + Style.spacingL; }
        return Math.max(180, Math.min(260, root.width - root.margin * 2 - Style.spacingL * 2 - before - root.moreWidth));
    }
    // The least width the active columns need: fixed ones as they are, every flex column at least 120 (artMin with a cover). A wider table than
    // the page scrolls sideways (the header and the rows move together).
    readonly property real neededWidth: {
        let w = root.moreWidth + Style.spacingL * (root.activeColumns.length + 1);
        for (const c of root.activeColumns) w += root.colW(c) ? root.colW(c) : (c.art ? root.artMin : 120);   // a title column keeps room for its cover and a readable line
        return w;
    }
    // Fixed columns keep their width, the rest share what's left by flex.
    function widths(total) {
        const gaps = Style.spacingL * (root.activeColumns.length - 1);
        let fixed = 0, flex = 0;
        for (const c of root.activeColumns) { if (root.colW(c)) fixed += root.colW(c); else flex += c.flex || 1; }
        let room = Math.max(0, total - fixed - gaps - root.moreWidth - Style.spacingL * 2);
        // A column with a cover (the title) keeps at least artMin; the others share what is left.
        let keep = 0, rest = flex;
        for (const c of root.activeColumns) if (!root.colW(c) && c.art && room * (c.flex || 1) / flex < root.artMin) { keep += root.artMin; rest -= (c.flex || 1); }
        const share = Math.max(0, room - keep);
        return root.activeColumns.map(c => {
            if (root.colW(c)) return root.colW(c);
            if (c.art && room * (c.flex || 1) / flex < root.artMin) return root.artMin;
            return share * (c.flex || 1) / Math.max(1, rest);
        });
    }

    DListView {
        footer: Item { width: 1; height: Ui.pageEndInset }
        id: list
        // No current row. Otherwise rows coming into an empty view (every filter or Focus change) make row 0 current, and
        // ListView gives the current row the view's focus: the search field in the header lost it after one letter.
        currentIndex: -1
        HeaderFocus { view: list }
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        spacing: 2
        model: root.rows
        // The header (toolbar, chips, Focus panel) changes height: keep the top in view unless the user scrolled away.
        // "At the top" is read when the header changes, from where the view sits against the old header (the view
        // holds the first row still, or has already moved to the new top), so a wheel, the scroll bar or the keys
        // count as scrolling away too: only flicks did, and opening the queue (a narrower header that wraps) threw a
        // wheel-scrolled page back to the top (#21).
        property real headerHeight: 0
        Connections {
            target: list.headerItem
            function onHeightChanged() {
                const wasTop = list.contentY <= -list.headerHeight + 1 || list.contentY <= list.originY + 1;
                list.headerHeight = list.headerItem.height;
                if (wasTop)
                    Qt.callLater(() => list.positionViewAtBeginning());
            }
        }
        readonly property real rowWidth: Math.max(width, root.neededWidth)
        contentWidth: rowWidth
        sidewaysTarget: list
        flickableDirection: Flickable.AutoFlickDirection
        ScrollBar.horizontal: ScrollBar { policy: list.contentWidth > list.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        readonly property var colWidths: root.widths(rowWidth)
        header: Column {
            width: list.rowWidth
            bottomPadding: Style.spacingS
            spacing: Style.spacingL
            property alias browserBar: bar
            PageHeader {
                id: head
                width: list.width
                title: root.title
                subtitle: root.rows && root.rows.count > 0 ? (root.narrowed && root.totalCount > 0 ? root.rows.count.toLocaleString(Qt.locale(), "f", 0) + " of " + Ui.countOf(root.totalCount, root.noun) : Ui.countOf(root.rows.count, root.noun))
                        : root.rows && root.rows.loading ? "" : "Nothing here yet."
            }
            LoadingState { visible: !!root.rows && !!root.rows.loading && root.rows.count === 0; width: list.width }
            Loader { active: root.titleExtra !== null; sourceComponent: root.titleExtra }
            LibraryEmpty { width: list.width; noun: root.noun; empty: (root.browserPage === "tracks" || root.browserPage === "works") && !!root.rows && root.rows.count === 0 && !root.rows.loading; narrowed: root.narrowed }
            BrowserBar {
                id: bar
                header: head
                visible: root.browserPage !== ""
                page: root.browserPage
                hasFilter: false
                hasSmart: root.smartPlaylist
                noun: root.noun
                barWidth: list.width
                empty: !!root.rows && root.rows.count === 0 && !root.rows.loading
                tools: Component {
                    Row {
                        spacing: Style.spacingS
                        LoomButton {
                            visible: root.selectRole !== ""
                            variant: root.selecting ? "filled" : "tonal"
                            iconName: "checklist"
                            text: "Select"
                            buttonHeight: Style.buttonHeightXS
                            onClicked: tableSel.toggleMode()
                        }
                        // Roon's column chooser: the defaults can go, the extra columns come in; Restore defaults.
                        LoomIconButton {
                            id: gear
                            buttonSize: Style.buttonHeightXS
                            iconSize: Style.iconSizeMedium
                            variant: "tonal"
                            iconName: "settings"
                            tooltipText: "Choose columns"
                            onClicked: colMenu.open()
                            ActionMenu {
                                id: colMenu
                                y: gear.height + Style.spacingXS
                                x: gear.width - width
                                items: [{ header: true, text: "COLUMNS" }]
                                    .concat(root.columns.map(c => ({ text: c.menuTitle || c.title, toggle: true, checked: (root.colPrefs.off || []).indexOf(c.role) < 0, action: "d:" + c.role, keepOpen: true })))
                                    .concat(root.extraColumns.map(c => ({ text: c.menuTitle || c.title, toggle: true, checked: (root.colPrefs.on || []).indexOf(c.role) >= 0, action: "x:" + c.role, keepOpen: true })))
                                    .concat([{ separator: true }, { text: "Restore defaults", icon: "restart_alt", action: "reset" }])
                                onTriggered: a => {
                                    if (a === "reset") colStore.json = "{}";
                                    else root.toggleColumn(a.substring(2), a.charAt(0) === "x");
                                }
                            }
                        }
                    }
                }
            }
            Row {
                visible: root.selectRole !== "" && root.browserPage === ""
                spacing: Style.spacingS
                LoomButton {
                    variant: root.selecting ? "filled" : "tonal"
                    iconName: "checklist"
                    text: "Select"
                    buttonHeight: Style.buttonHeightS
                    onClicked: tableSel.toggleMode()
                }
            }
            // Column headers.
            Item {
                width: parent.width
                height: 36
                Row {
                    x: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingL
                    Repeater {
                        model: root.activeColumns
                        delegate: Item {
                            id: head
                            required property var modelData
                            required property int index
                            readonly property bool active: modelData.sort !== "" && root.sort.key === modelData.sort
                            width: list.colWidths[index] || 0
                            height: 32
                            Rectangle {
                                anchors.fill: headRow
                                anchors.margins: -Style.spacingXS
                                radius: Style.cornerRadiusS
                                visible: head.modelData.sort !== ""
                                color: headMouse.pressed ? Style.withAlpha(Style.onSurface, Style.stateLayerPressed)
                                     : headMouse.containsMouse ? Style.withAlpha(Style.onSurface, Style.stateLayerHover) : "transparent"
                            }
                            readonly property string fkey: modelData.filterKey || ""
                            readonly property bool searching: fkey !== "" && (root.searchOpen === fkey || !!root.colFilters[fkey])
                            FilterInput {
                                id: fInput
                                visible: head.searching
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width
                                fieldHeight: 28
                                height: 28
                                placeholderText: ""
                                text: root.colFilters[head.fkey] || ""
                                Accessible.name: "Search " + head.modelData.title
                                onVisibleChanged: if (visible && root.searchOpen === head.fkey) forceActiveFocus()
                                onEdited: fDelay.restart()
                                onCleared: { fDelay.stop(); root.searchOpen = ""; root.setColumnFilter(head.fkey, ""); }
                                Keys.onEscapePressed: { fDelay.stop(); text = ""; root.searchOpen = ""; root.setColumnFilter(head.fkey, ""); }
                                Timer { id: fDelay; interval: 300; onTriggered: root.setColumnFilter(head.fkey, fInput.text) }
                            }
                            LoomIconButton {
                                visible: head.fkey !== "" && !head.searching
                                x: headRow.x + headRow.width + Style.spacingXS
                                anchors.verticalCenter: parent.verticalCenter
                                buttonSize: 28
                                iconSize: Style.iconSizeSmall
                                iconName: "search"
                                tooltipText: "Search " + head.modelData.title.toLowerCase()
                                onClicked: root.searchOpen = head.fkey
                            }
                            Row {
                                id: headRow
                                visible: !head.searching
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Style.spacingXS
                                LineText {
                                    text: head.modelData.title
                                    anchors.verticalCenter: parent.verticalCenter
                                    font.pixelSize: Style.fontSizeSmall
                                    font.weight: Style.fontWeightBold
                                    color: head.active ? Style.primary : Style.onSurfaceVariant
                                }
                                DIcon {
                                    visible: head.active
                                    name: root.sort.asc ? "arrow_drop_up" : "arrow_drop_down"
                                    size: Style.iconSizeMedium
                                    color: Style.primary
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            MouseArea {
                                id: headMouse
                                anchors.fill: headRow
                                anchors.margins: -Style.spacingXS
                                enabled: head.modelData.sort !== ""
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Roon.chooseSort(root.sortPage, head.modelData.sort)
                            }
                            // The drag handle on the header's edge: a drag resizes the column, the width is remembered.
                            Rectangle {
                                x: head.width + Style.spacingL / 2 - width / 2
                                anchors.verticalCenter: parent.verticalCenter
                                width: 2; height: 18; radius: 1
                                color: gripMouse.containsMouse || gripMouse.pressed ? Style.primary : Style.outlineVariant
                                MouseArea {
                                    id: gripMouse
                                    property real startX: 0
                                    property real startW: 0
                                    anchors.centerIn: parent
                                    width: 14; height: 32
                                    hoverEnabled: true
                                    cursorShape: Qt.SplitHCursor
                                    preventStealing: true
                                    onPressed: mouse => { startX = mapToItem(root, mouse.x, 0).x; startW = head.width; }
                                    onPositionChanged: mouse => {
                                        if (!pressed) return;
                                        root.liveRole = head.modelData.role;
                                        root.liveWidth = Math.max(56, Math.min(900, startW + mapToItem(root, mouse.x, 0).x - startX));
                                    }
                                    onReleased: { if (root.liveRole !== "") root.saveWidth(root.liveRole, root.liveWidth); root.liveRole = ""; root.liveWidth = 0; }
                                }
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
            width: list.rowWidth
            height: 60
            first: index === 0
            last: index === list.count - 1
            readonly property bool nowPlaying: !!row.model.trackKey && row.model.trackKey === Roon.nowPlayingInfo.trackKey
            // The row as one object (its list roles, favorite, marks), read once for all its cells.
            readonly property var rowData: root.rows ? root.rows.get(index) || ({}) : ({})
            readonly property bool ticked: root.selecting && !!root.selectRole && tableSel.ticked(row.model[root.selectRole])
            selectable: !!root.selectRole
            onSelectRequested: { if (!tableSel.active) tableSel.begin(); root.toggleSelected(root.rows.get(index)); }
            selected: nowPlaying || ticked
            onClicked: root.selecting ? root.toggleSelected(root.rows.get(index)) : root.activated(root.rows.get(index))
            onContextRequested: (x, y) => { if (root.showMore) root.moreRequested(root.rows.get(index), row.pointerAt(x, y)); }
            // The select box and the ⋯ stay at the visible right edge when the table scrolls sideways.
            DCheck {
                visible: root.selecting
                width: 40
                x: list.contentX + list.width - width - (root.showMore ? 44 : 0) - Style.spacingL * 2
                anchors.verticalCenter: parent.verticalCenter
                checked: row.ticked
                onToggled: root.toggleSelected(root.rows.get(row.index))
                Accessible.name: "Select " + (row.model.title || "")
            }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingL
                Repeater {
                    model: root.activeColumns
                    // Each cell makes only the one view its column shows (a cover and title, links, a link, a path or plain
                    // text), and reads the row through the row's one rowData: a row of a long table is made on every
                    // frame of a fast scroll.
                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        width: list.colWidths[index] || 0
                        height: 44
                        // The names of a links column (artists / composers of the row) as the row's own list.
                        readonly property var linkList: cell.modelData.linksRole ? (row.rowData[cell.modelData.linksRole] || []) : []
                        readonly property bool hasLinks: (linkList.length || 0) > 0
                        Loader {
                            anchors.fill: parent
                            sourceComponent: cell.modelData.art ? artCell
                                           : cell.hasLinks ? linksCell
                                           : cell.modelData.linkKey && row.model[cell.modelData.linkKey] ? linkCell
                                           : cell.modelData.pathLink ? pathCell : textCell
                        }
                        // Roon's favorite heart: it toggles favorite, and shows a ban.
                        Loader {
                            id: heartLoader
                            active: !!cell.modelData.heart && (row.rowData.favorite !== undefined || row.rowData.banned !== undefined || row.rowData.kind === "work")
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            sourceComponent: LoomIconButton {
                                readonly property var r: row.rowData
                                buttonSize: 36; iconSize: Style.iconSizeMedium
                                iconName: r.banned ? "block" : "favorite"
                                iconFilled: !!r.favorite
                                iconColor: r.favorite ? Style.error : Style.onSurfaceVariant
                                tooltipText: r.banned ? "Banned" : r.favorite ? "Remove from favorites" : "Add to favorites"
                                onClicked: root.heartClicked(r)
                            }
                        }
                        Component {
                            id: artCell
                            Row {
                                spacing: Style.spacingM
                                Item {
                                    width: 44; height: 44
                                    CoverArt {
                                        anchors.fill: parent
                                        visible: !row.nowPlaying
                                        radius: Style.cornerRadiusS
                                        requestSize: 88
                                        imageKey: row.model.image || ""
                                        placeholderIcon: root.placeholderIcon
                                    }
                                    Loader {
                                        anchors.fill: parent
                                        active: row.nowPlaying
                                        sourceComponent: Rectangle {
                                            radius: Style.cornerRadiusS
                                            color: Style.withAlpha(Style.secondaryContainer, 0.85)
                                            NowPlayingBars { anchors.centerIn: parent; color: Style.onSecondaryContainer }
                                        }
                                    }
                                }
                                Column {
                                    width: cell.width - 44 - Style.spacingM - (heartLoader.item ? heartLoader.item.width + Style.spacingXS : 0)
                                    anchors.verticalCenter: parent.verticalCenter
                                    LineText {
                                        width: parent.width
                                        text: root.cellText(row.model, cell.modelData)
                                        font.pixelSize: Style.fontSizeLarge
                                        maximumLineCount: marksLine.visible ? 1 : 2
                                        wrapMode: Text.Wrap
                                        elide: Text.ElideRight
                                    }
                                    // Roon's marks on a track row: red "Unavailable" / "Corrupt" / "Live", the lyrics marks, and the
                                    // source ("Local" or the streaming service).
                                    LineText {
                                        id: marksLine
                                        readonly property var r: row.rowData
                                        readonly property var marks: [].concat(r.available === false ? ["Unavailable"] : [], r.corrupt ? ["Corrupt"] : [], r.isLive ? ["Live"] : [])
                                        readonly property var info: [].concat(r.hasLrc ? ["LRC"] : r.hasLyrics ? ["Lyrics"] : [], r.service !== undefined ? [r.service || "Local"] : [])
                                        visible: marks.length + info.length > 0
                                        width: parent.width
                                        textFormat: Text.StyledText
                                        text: marks.map(m => "<font color=\"" + Style.error + "\">" + m + "</font>").concat(info).join("  ")
                                        font.pixelSize: Style.fontSizeSmall
                                        color: Style.onSurfaceVariant
                                    }
                                }
                            }
                        }
                        // Artist, composer and album names are links (track_browser_track_artists, ..._composers, the album).
                        Component {
                            id: linksCell
                            Item {
                                LinkLine {
                                    width: parent.width
                                    anchors.verticalCenter: parent.verticalCenter
                                    links: cell.linkList
                                    separator: " / "
                                    fontSize: Style.fontSizeMedium
                                    nameColor: Style.onSurfaceVariant
                                    elide: Text.ElideRight
                                    onActivated: key => root.linkActivated(cell.modelData.linkKind || "artist", key)
                                }
                            }
                        }
                        Component {
                            id: linkCell
                            Item {
                                LinkText {
                                    width: parent.width
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.cellText(row.model, cell.modelData)
                                    color: containsHover ? Style.primary : Style.onSurfaceVariant
                                    elide: Text.ElideRight
                                    readonly property bool containsHover: font.underline
                                    onActivated: root.linkActivated(cell.modelData.linkKind || "album", String(row.model[cell.modelData.linkKey]))
                                }
                            }
                        }
                        // Roon's location link (relative_path -> popup_skipped_path_location): the path opens its popup.
                        Component {
                            id: pathCell
                            Item {
                                LinkText {
                                    width: parent.width
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.cellText(row.model, cell.modelData)
                                    color: font.underline ? Style.primary : Style.onSurfaceVariant
                                    elide: Text.ElideRight
                                    onActivated: { pathPopup.get().path = String(row.model[cell.modelData.role] || ""); pathPopup.get().location = String(row.model.location || ""); pathPopup.get().open(); }
                                }
                            }
                        }
                        Component {
                            id: textCell
                            Item {
                                LineText {
                                    width: parent.width
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.cellText(row.model, cell.modelData)
                                    color: Style.onSurfaceVariant
                                    elide: Text.ElideRight
                                    font.features: cell.modelData.tnum ? { "tnum": 1 } : ({})
                                }
                            }
                        }
                    }
                }
            }
            // What scrolls sideways goes under the pinned buttons, not through them.
            Rectangle {
                visible: list.contentWidth - list.contentX > list.width + 1 && (root.showMore || root.selecting)
                x: list.contentX + list.width - width - Style.spacingL
                y: Style.layerOutlineWidth
                width: root.moreWidth + Style.spacingL
                height: parent.height - y * 2
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Style.withAlpha(row.background.color, 0) }
                    GradientStop { position: 0.3; color: row.background.color }
                }
            }
            LoomIconButton {
                id: moreButton
                visible: root.showMore
                x: list.contentX + list.width - width - Style.spacingL * 2   // inside the row's own 16 px side padding
                anchors.verticalCenter: parent.verticalCenter
                iconName: "more_horiz"
                tooltipText: "More"
                onClicked: root.moreRequested(root.rows.get(row.index), moreButton)
            }
        }
    }
    // popup_skipped_path_location: where the file is.
    Lazy {
        id: pathPopup
        LoomDialog {
            id: pathPopup
            property string path: ""
            property string location: ""
            heading: "File location"
            dialogWidth: 520
            LineText { visible: pathPopup.location !== ""; width: parent.width; text: "Storage location: " + pathPopup.location; color: Style.onSurfaceVariant; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
            LineText { width: parent.width; text: pathPopup.path; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Copy path"; onClicked: { clip.copy(pathPopup.path); pathPopup.close(); } },
                LoomButton { text: "Done"; onClicked: pathPopup.close() }
            ]
            ClipboardHelper { id: clip }
        }
    }
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: tableSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: tableSel.selectNone() }
    SelectionBar { sel: tableSel; visible: tableSel.active }
}
