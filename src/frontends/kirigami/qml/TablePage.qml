import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's table browsers (My Tracks, My Compositions; survey N5b, N5c): no sort dropdown, the column
// headers sort. The active header is in the accent colour with ▲/▼ (clicking it flips the
// direction, another header starts in its own; "#" doesn't sort), the gear chooses the columns
// (with Restore defaults), a row plays (tracks) or opens (compositions), ⋯ is the item menu.
// On a phone the table is two-line rows and the headers become one Sort menu.
// columns: [{ id, role, title, sort ("" = not sortable), width (gridUnits) | flex, art, tnum, link, fixed (can't be hidden), off (hidden until chosen) }]
// Above the rows (scrolling with them): BrowserBar, the play split, Focus and heart of Tracks / Compositions (filterable pages).
// The Filter field sends the page's browser view to the Core, which narrows the list there (a sort click keeps it).
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    function reload() {}

    property string listName: "tracks"       // Roon.library(listName)
    property string sortPage: "tracks"
    property string noun: "tracks"
    property string menuKind: "track"        // the ⋯ menu's kind
    property string placeholderIcon: "audio-x-generic"
    property string emptyText: "Nothing here yet."
    property var columns: []
    property string menuContext: "tracks"    // the track menu's context (History has none)
    property string sectionRole: ""          // a row role to group rows under headings (History's days)
    // Roon's multi-select: a right click or a long press ticks the row, a tap then ticks more, and the
    // selection bar takes over the top bar. selectRole is the row field the selection is keyed by.
    property bool filterable: false          // a Filter field that narrows the list in the Core (tracks, compositions, history)
    property bool browserTools: true         // play split / Focus / heart above the rows (not on History)
    readonly property var bviews: Roon.browserViews || ({})
    readonly property var bview: bviews[sortPage] || ({})
    function setFilter(t) {
        const v = Object.assign({}, bview);
        v.filter = t;
        Roon.setBrowserView(sortPage, v);
    }
    function openFocus() { if (list.headerItem && list.headerItem.bar) list.headerItem.bar.focusOpen = true; }
    property bool selectable: false
    // My Tracks: Roon's selection bar (Select button or Ctrl+click, then Play, ⋯, Edit, Delete); right click and long press
    // keep opening the item menu there.
    property bool libraryBar: false
    property bool selectMode: false
    property string selectRole: "playOid"
    property var selected: ({})
    readonly property int selCount: Object.keys(selected).length
    function rowKey(r) { return String(r && r[selectRole] !== undefined ? r[selectRole] : ""); }
    function toggleSel(r) {
        const k = rowKey(r);
        if (k === "")
            return;
        const s = Object.assign({}, selected);
        if (s[k]) delete s[k];
        else s[k] = true;
        selected = s;
    }
    function selectAll() {
        const s = {};
        for (let i = 0; i < rows.count; i++) { const k = rowKey(rows.get(i)); if (k !== "") s[k] = true; }
        selected = s;
    }
    function clearSel() { selected = ({}); }
    function endSelect() { selected = ({}); selectMode = false; }
    function selectedRow() {
        for (let i = 0; i < rows.count; i++) { const r = rows.get(i); if (selected[rowKey(r)]) return r; }
        return null;
    }
    // Screenshot hooks ("history@shotSelect", "history@shotEditor"): tick two rows, optionally open the History editor.
    function shotSelect() { for (let i = 0; i < 2; i++) toggleSel(rows.get(i)); }
    // Screenshot hook ("tracks@shotBar@1"): the selection bar with n tracks ticked.
    function shotBar(n) { selectMode = true; for (let i = 0; i < (Number(n) || 1); i++) toggleSel(rows.get(i + 1)); }
    function shotEditor() { shotSelect(); historyEditor.plays = Object.keys(selected); historyEditor.open(); }
    Shortcut { sequence: "Ctrl+A"; enabled: (pg.selectable || pg.selectMode) && pg.visible; onActivated: pg.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: (pg.selectable || pg.selectMode) && pg.visible; onActivated: pg.clearSel() }

    readonly property var rows: Roon.library(listName)
    readonly property var sort: Roon.sorts[sortPage] || ({})
    readonly property var sortOptions: Roon.sortOptions(sortPage)
    readonly property bool compact: width < Kirigami.Units.gridUnit * 42

    Settings {
        id: store
        category: "table-" + pg.sortPage
        property string hidden: "[]"
        property string extra: "[]"
    }
    readonly property var hiddenIds: { try { return JSON.parse(store.hidden || "[]"); } catch (e) { return []; } }
    readonly property var extraIds: { try { return JSON.parse(store.extra || "[]"); } catch (e) { return []; } }
    // Columns shown by default are taken away by the gear menu; the optional ones (off) are added by it.
    function columnOn(c) { return c.fixed || (c.off ? extraIds.indexOf(c.id) >= 0 : hiddenIds.indexOf(c.id) < 0); }
    readonly property var shown: columns.filter(columnOn)
    function toggleColumn(c) {
        const optional = !!c.off;
        const h = (optional ? extraIds : hiddenIds).slice();
        const i = h.indexOf(c.id);
        if (i >= 0)
            h.splice(i, 1);
        else
            h.push(c.id);
        if (optional)
            store.extra = JSON.stringify(h);
        else
            store.hidden = JSON.stringify(h);
    }

    // Fixed columns keep their width, the rest share what is left by flex.
    // The playing row's text: the highlight pulled toward the text colour, readable on any scheme.
    readonly property color accent: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.35)
    readonly property real rowPad: Kirigami.Units.largeSpacing
    readonly property real moreWidth: Kirigami.Units.gridUnit * 2.4
    function widths(total) {
        const sp = Kirigami.Units.largeSpacing;
        const gaps = sp * shown.length;     // between columns, and before ⋯
        let fixed = 0, flex = 0;
        for (const c of shown) {
            if (c.width) fixed += c.width * Kirigami.Units.gridUnit;
            else flex += c.flex || 1;
        }
        const room = Math.max(0, total - rowPad * 2 - fixed - gaps - moreWidth);
        return shown.map(c => c.width ? c.width * Kirigami.Units.gridUnit : room * (c.flex || 1) / flex);
    }
    readonly property var colW: widths(list.width)

    readonly property bool narrowedNow: !!bview.favorites || (bview.focus || []).length > 0 || (bview.filter || "").trim() !== ""
    readonly property string emptyHint: !!bview.favorites && (bview.focus || []).length > 0 ? "Try turning off favorites, or remove some focus criteria."
        : !!bview.favorites ? "Try turning off favorites."
        : (bview.focus || []).length > 0 ? "Try removing some focus criteria." : "Try a different filter."
    function count() { return rows ? rows.total : 0; }
    function num(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0); }

    function activate(r) {
        if (menuKind === "track") {
            if (r.oid) Roon.trackAction(r.oid, "now");
        } else if (r.key) {
            root.openWork(r.key);
        }
    }
    function openMenu(r) {
        if (!r.oid)
            return;
        root.openContextMenu(menuKind, r.oid, menuKind === "track"
            ? { context: menuContext, title: r.title, subtitle: r.subtitle, image: r.image }
            : { context: "grid", title: r.title, subtitle: r.subtitle, image: r.image });
    }

    // Screenshot hook (Main passes the page's key as navArgs.shot): "gear" opens the column chooser, "sort" the phone sort menu.
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: {
            if (pg.navArgs.shot === "gear") gear.clicked();
            else if (pg.navArgs.shot === "sort") compactSort.clicked();
            else if (pg.navArgs.shot === "colchooser") gearMenu.popup(gear, gear.width - gearMenu.implicitWidth, gear.height);
            else if (list.headerItem && list.headerItem.bar) list.headerItem.bar.shot(String(pg.navArgs.shot));
        }
    }

    title: sortPage === "tracks" ? "My Tracks" : sortPage === "works" ? "My Compositions" : "History"

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: ColumnLayout {
            spacing: 0
            SelectionBar {
                Layout.fillWidth: true
                visible: pg.libraryBar && pg.selectMode
                count: pg.selCount
                onCleared: pg.endSelect()
                onSelectAll: pg.selectAll()
                onPlayClicked: root.selectionAct("play", "track", pg.selectedRow(), null, pg.menuContext)
                onMoreClicked: anchor => root.selectionAct("more", "track", pg.selectedRow(), anchor, pg.menuContext)
                onEditClicked: root.selectionAct("edit", "track", pg.selectedRow(), null, pg.menuContext)
                onDeleteClicked: root.selectionAct("delete", "track", pg.selectedRow(), null, pg.menuContext)
            }
            RowLayout {
                Layout.fillWidth: true
                visible: pg.selectable && pg.selCount > 0
                Controls.ToolButton {
                    icon.name: "window-close"
                    text: "Select none"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: pg.clearSel()
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text + " (Ctrl+D)"
                }
                Controls.Label {
                    Layout.fillWidth: true
                    text: pg.selCount + " selected"
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Controls.Button { text: "Select all"; flat: true; onClicked: pg.selectAll() }
                Controls.Button {
                    text: "History editor"
                    icon.name: "document-edit"
                    highlighted: true
                    onClicked: { historyEditor.plays = Object.keys(pg.selected); historyEditor.open(); }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !(pg.selectable && pg.selCount > 0) && !(pg.libraryBar && pg.selectMode)
                Controls.Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.smallSpacing
                    text: pg.rows && pg.rows.total > 0 ? pg.num(pg.rows.total) + " " + pg.noun
                          : pg.rows && pg.rows.loading ? "Loading…" : ""
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                }
                Controls.ToolButton {
                    visible: pg.libraryBar
                    icon.name: "edit-select-all"
                    text: "Select"
                    display: pg.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                    onClicked: pg.selectMode = true
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: "Select tracks (or Ctrl+click)"
                }
                Kirigami.SearchField {
                    id: tableFilter
                    visible: pg.filterable
                    Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.compact ? 9 : 14)
                    placeholderText: "Filter"
                    text: pg.bview.filter || ""
                    onTextEdited: tableFilterTimer.restart()
                }
                Timer {
                    id: tableFilterTimer
                    interval: 350
                    onTriggered: pg.setFilter(tableFilter.text.trim())
                }
                Controls.ToolButton {
                    id: compactSort
                    visible: pg.compact && pg.columns.some(c => c.sort !== "")
                    icon.name: "view-sort"
                    text: "Sort"
                    onClicked: compactMenu.popup(compactSort, 0, compactSort.height)
                    SheetMenu {
                        id: compactMenu
                        Repeater {
                            model: pg.columns.filter(c => c.sort !== "")
                            delegate: Controls.MenuItem {
                                required property var modelData
                                text: modelData.title
                                checkable: true
                                checked: pg.sort.key === modelData.sort
                                icon.name: checked ? (pg.sort.asc ? "view-sort-ascending" : "view-sort-descending") : ""
                                onTriggered: Roon.chooseSort(pg.sortPage, modelData.sort)
                            }
                        }
                    }
                }
                Controls.ToolButton {
                    id: gear
                    visible: !pg.compact
                    icon.name: "configure"
                    text: "Choose columns"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: gearMenu.popup(gear, gear.width - gearMenu.implicitWidth, gear.height)
                    SheetMenu {
                        id: gearMenu
                        Repeater {
                            model: pg.columns
                            delegate: Controls.MenuItem {
                                required property var modelData
                                text: modelData.title
                                checkable: true
                                checked: pg.columnOn(modelData)
                                // The column the list is sorted by can't be taken away.
                                enabled: !modelData.fixed && pg.sort.key !== modelData.sort
                                onTriggered: pg.toggleColumn(modelData)
                            }
                        }
                        Controls.MenuSeparator {}
                        Controls.MenuItem { text: "Restore defaults"; icon.name: "edit-undo"; onTriggered: { store.hidden = "[]"; store.extra = "[]"; } }
                    }
                }
            }
            // Column headers: sort by clicking.
            Item {
                visible: !pg.compact
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 2
                Row {
                    x: pg.rowPad - Kirigami.Units.smallSpacing
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: pg.shown
                        delegate: Item {
                            id: head
                            required property var modelData
                            required property int index
                            readonly property bool active: modelData.sort !== "" && pg.sort.key === modelData.sort
                            width: pg.colW[index] || 0
                            height: Kirigami.Units.gridUnit * 1.8
                            Controls.AbstractButton {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(parent.width, implicitWidth)
                                enabled: head.modelData.sort !== ""
                                hoverEnabled: true
                                padding: Kirigami.Units.smallSpacing
                                text: head.modelData.title
                                onClicked: Roon.chooseSort(pg.sortPage, head.modelData.sort)
                                Accessible.role: Accessible.Button
                                background: Rectangle {
                                    radius: Kirigami.Units.cornerRadius
                                    color: parent.hovered && parent.enabled ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08) : "transparent"
                                }
                                contentItem: RowLayout {
                                    spacing: Kirigami.Units.smallSpacing
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: head.modelData.title
                                        elide: Text.ElideRight
                                        font.pointSize: Ui.smallFont.pointSize
                                        font.weight: Font.Bold
                                        color: head.active ? pg.accent : Kirigami.Theme.disabledTextColor
                                    }
                                    Kirigami.Icon {
                                        visible: head.active
                                        source: pg.sort.asc ? "arrow-up" : "arrow-down"
                                        color: pg.accent
                                        isMask: true
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                        Layout.preferredHeight: Layout.preferredWidth
                                    }
                                }
                            }
                        }
                    }
                }
                Kirigami.Separator { anchors.bottom: parent.bottom; width: parent.width }
            }
        }
    }

    HistoryEditorDialog { id: historyEditor; onDone: pg.clearSel() }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        clip: true
        model: pg.rows
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        // The header grows with the Focus panel; a ListView keeps the first row where it was and pushes the header
        // up out of view. Keep the top in view unless the user has scrolled away.
        property bool atTop: true
        onMovementEnded: atTop = atYBeginning
        Connections {
            target: list.headerItem
            function onHeightChanged() { if (list.atTop) Qt.callLater(() => list.positionViewAtBeginning()); }
        }
        header: Loader {
            width: ListView.view ? ListView.view.width : 0
            active: pg.browserTools
            visible: active
            readonly property var bar: item ? item.bar : null
            sourceComponent: Item {
                readonly property alias bar: toolsBar
                width: parent ? parent.width : 0
                height: toolsBar.implicitHeight + Kirigami.Units.largeSpacing
                BrowserBar {
                    id: toolsBar
                    x: Kirigami.Units.smallSpacing
                    width: parent.width - Kirigami.Units.smallSpacing * 2
                    page: pg.sortPage
                    showFilter: false
                    showSort: false
                }
            }
        }
        section.property: pg.sectionRole
        section.criteria: ViewSection.FullString
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            width: ListView.view ? ListView.view.width : 0
            label: section
        }
        delegate: Controls.ItemDelegate {
            id: row
            required property int index
            required property var model
            readonly property bool nowPlaying: !!model.trackKey && model.trackKey === Roon.nowPlayingInfo.trackKey
            width: ListView.view.width
            leftPadding: pg.rowPad
            rightPadding: pg.rowPad
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.smallSpacing
            highlighted: (pg.selectable || pg.selectMode) && !!pg.selected[pg.rowKey(row.model)]
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if ((pg.selectable && pg.selCount > 0) || pg.selectMode)
                    pg.toggleSel(pg.rows.get(index));
                else
                    pg.activate(pg.rows.get(index));
            }
            // Ctrl+click ticks the row (and starts selecting), as in any file list.
            TapHandler {
                enabled: pg.libraryBar
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; pg.selectMode = true; pg.toggleSel(pg.rows.get(row.index)); }
            }
            ContextTrigger {
                id: hold
                menuEnabled: !pg.selectable
                alwaysConsume: pg.selectable
                onRequested: if (pg.selectable) pg.toggleSel(pg.rows.get(row.index))
                menuKind: pg.menuKind
                menuOid: row.model.oid || ""
                menuHint: pg.menuKind === "track"
                    ? { context: pg.menuContext, title: row.model.title, subtitle: row.model.subtitle, image: row.model.image }
                    : { context: "grid", title: row.model.title, subtitle: row.model.subtitle, image: row.model.image }
            }

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                // Wide: one cell per column.
                Repeater {
                    model: pg.compact ? [] : pg.shown
                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        Layout.preferredWidth: pg.colW[index] || 0
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.8
                        RowLayout {
                            visible: !!cell.modelData.art
                            anchors.fill: parent
                            spacing: Kirigami.Units.largeSpacing
                            Item {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                Layout.preferredHeight: Layout.preferredWidth
                                CoverImage {
                                    anchors.fill: parent
                                    imageKey: row.model.image || ""
                                    requestSize: 120
                                    fallbackIcon: pg.placeholderIcon
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    visible: row.nowPlaying
                                    radius: Kirigami.Units.cornerRadius
                                    color: Qt.rgba(0, 0, 0, 0.55)
                                    NowPlayingBars { anchors.centerIn: parent; color: "white" }
                                }
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: row.model[cell.modelData.role] || ""
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                color: row.nowPlaying ? pg.accent : Kirigami.Theme.textColor
                            }
                        }
                        LinkText {
                            visible: !cell.modelData.art
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            text: cell.modelData.format === "time" ? (row.model[cell.modelData.role] > 0 ? Ui.formatTime(row.model[cell.modelData.role]) : "") : (row.model[cell.modelData.role] || "")
                            href: cell.modelData.link && row.model.albumKey ? Router.href("album", row.model.albumKey) : ""
                            baseColor: Kirigami.Theme.disabledTextColor
                            font.features: cell.modelData.tnum ? { "tnum": 1 } : ({})
                        }
                    }
                }
                // Phone: cover, title over "artist · album", length.
                RowLayout {
                    visible: pg.compact
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                        Layout.preferredHeight: Layout.preferredWidth
                        CoverImage {
                            anchors.fill: parent
                            imageKey: row.model.image || ""
                            requestSize: 120
                            fallbackIcon: pg.placeholderIcon
                        }
                        Rectangle {
                            anchors.fill: parent
                            visible: row.nowPlaying
                            radius: Kirigami.Units.cornerRadius
                            color: Qt.rgba(0, 0, 0, 0.55)
                            NowPlayingBars { anchors.centerIn: parent; color: "white" }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.model.title || ""
                            elide: Text.ElideRight
                            color: row.nowPlaying ? pg.accent : Kirigami.Theme.textColor
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: [row.model.subtitle, pg.menuKind === "track" ? row.model.albumTitle : row.model.form].filter(s => !!s).join(" · ")
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                    Controls.Label {
                        visible: pg.menuKind === "track" && !!row.model.trailing
                        text: row.model.trailing || ""
                        color: Kirigami.Theme.disabledTextColor
                        font.features: { "tnum": 1 }
                    }
                }
                Controls.ToolButton {
                    Layout.preferredWidth: pg.moreWidth
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    enabled: !!row.model.oid
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: pg.openMenu(pg.rows.get(row.index))
                }
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: list.count === 0 && !!pg.rows && pg.rows.loading
            running: visible
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0 && !!pg.rows && !pg.rows.loading
            text: pg.narrowedNow ? "No " + pg.noun + " match" : pg.emptyText
            explanation: pg.narrowedNow ? pg.emptyHint : ""
            icon.name: pg.placeholderIcon
        }
    }
}
