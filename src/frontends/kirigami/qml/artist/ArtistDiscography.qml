import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ArtistRows.js" as Rows

// The artist page's Discography tab (DT-68, DT-69, DT-71): a header with the View menu (Albums / Recordings), "Sort by" and its
// direction, "Filter", the Library toggle, the heart, Focus and the applied Focus values; then Roon's groups ("Main albums",
// "Singles and EPs", "Composed by", "Production", "Appearances", "Compilations", "Bootlegs", "More from") with Show more and a
// "View all" button, or the recordings. Everything that changes the view goes to loomd as artistDiscographyView /
// artistRecordingsView {view}; the Core answers with the artist prop again.
ColumnLayout {
    id: root
    property var ar: ({})
    property string mode: "albums"          // albums | recordings
    property bool focusOpen: false
    spacing: Kirigami.Units.largeSpacing

    readonly property bool recordings: mode === "recordings" && (ar.discographyViews || []).indexOf("recordings") >= 0
    readonly property var viewNow: (recordings ? ar.recordingsView : ar.discographyView) || ({})
    readonly property var focusColumns: (recordings ? ar.recordingsFocus : ar.discographyFocus) || []
    readonly property var counts: (recordings ? ar.recordingsFocusCounts : ar.discographyFocusCounts) || ({})
    readonly property var applied: viewNow.focus || []
    readonly property bool streaming: (Roon.services || []).length > 0
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    readonly property var groups: ar.discography || []

    readonly property var albumSorts: [{ text: "Date", value: "Date" }, { text: "Popularity", value: "Popularity" }, { text: "Title", value: "Title" }]
    readonly property var recordingSorts: [{ text: "Release date", value: "ReleaseDate" }, { text: "Recording date", value: "Date" },
                                           { text: "Popularity", value: "Popularity" }, { text: "Title", value: "Title" }]
    readonly property var sorts: recordings ? recordingSorts : albumSorts
    readonly property string sortNow: {
        const s = String(viewNow.sort || "Popularity").toLowerCase();
        return (sorts.find(x => x.value.toLowerCase() === s) || { value: "Popularity" }).value;
    }
    readonly property bool ascending: viewNow.ascending === undefined || viewNow.ascending === null ? sortNow !== "Popularity" : !!viewNow.ascending
    readonly property bool onlyComplete: viewNow.complete === undefined ? !!Roon.prefs.onlyCompletePerformances : !!viewNow.complete
    readonly property var modeMap: {
        const m = {}, own = Array.isArray(viewNow.modes) ? {} : (viewNow.modes || {});
        for (const c of focusColumns)
            m[c.id] = own[c.id] || c.mode || (c.id === "labels" ? "any" : "all");
        return m;
    }

    function update(delta) {
        const v = Object.assign({}, viewNow);
        for (const k in delta) {
            if (delta[k] === undefined)
                delete v[k];
            else
                v[k] = delta[k];
        }
        if (Array.isArray(v.modes))
            v.modes = {};
        Roon.muse(recordings ? "artistRecordingsView" : "artistDiscographyView", { view: v });
    }
    function toggleValue(col, val) {
        const f = applied.slice();
        const at = f.findIndex(x => x.column === col.id && x.id === val.id);
        if (at >= 0)
            f.splice(at, 1);
        else
            f.push({ column: col.id, id: val.id, text: val.text, exclude: false });
        update({ focus: f });
    }
    function showMore(column) {
        moreLoader.active = true;
        moreLoader.item.column = column;
        moreLoader.item.open();
    }
    // Screenshot hooks.
    function shotFocus() { focusOpen = true; }
    function shotSort() { sortButton.clicked(); }
    function shotView() { viewButton.clicked(); }
    function shotRecordings() { mode = "recordings"; }
    function shotMoreDialog() { focusOpen = true; const c = focusColumns.find(x => (x.all || []).length > 0); if (c) showMore(c); }
    function shotApply() { focusOpen = true; const c = focusColumns[0]; if (c && c.values && c.values.length) toggleValue(c, c.values[0]); }

    // Recordings are loaded with the first view call when the page has not asked for them yet.
    onRecordingsChanged: if (recordings && ar.recordings === undefined && !ar.recordingsLoading) update({})

    Loader {
        id: moreLoader
        // Holds a dialog, nothing to lay out: a visible 0 px item here added a largeSpacing above the toolbar (21 px under
        // the tabs instead of blockGap).
        visible: false
        active: false
        sourceComponent: FocusMoreDialog {
            applied: root.applied
            onValueClicked: (column, value) => root.toggleValue(column, value)
        }
    }
    Timer { id: filterTimer; interval: 300; onTriggered: root.update({ text: filterField.text.trim() }) }

    // ---------------------------------------------------------------- header
    GridLayout {
        Layout.fillWidth: true
        columns: root.compact ? 1 : 2
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.smallSpacing
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.ToolButton {
                id: viewButton
                visible: (root.ar.discographyViews || []).length > 1
                icon.name: "view-list-details"
                text: "View: " + (root.recordings ? "Recordings" : "Albums")
                down: viewMenu.visible
                Accessible.role: Accessible.ButtonMenu
                onClicked: viewMenu.popup(viewButton, 0, viewButton.height)
                SheetMenu {
                    id: viewMenu
                    Controls.MenuItem { text: "Albums"; checkable: true; checked: !root.recordings; onTriggered: root.mode = "albums" }
                    Controls.MenuItem { text: "Recordings"; checkable: true; checked: root.recordings; onTriggered: root.mode = "recordings" }
                }
            }
            Controls.ToolButton {
                icon.name: root.focusOpen ? "arrow-down" : "arrow-right"
                text: "Focus"
                checkable: true
                checked: root.focusOpen
                onClicked: root.focusOpen = !root.focusOpen
            }
            Controls.ToolButton {
                icon.name: root.viewNow.favorites ? "emblem-favorite" : "emblem-favorite-symbolic"
                icon.color: root.viewNow.favorites ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                text: "Favorites only"
                display: Controls.AbstractButton.IconOnly
                checkable: true
                checked: !!root.viewNow.favorites
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.update({ favorites: !root.viewNow.favorites })
            }
            Controls.ToolButton {
                visible: root.streaming
                icon.name: "folder-music"
                text: "Library" + (root.counts.inLibrary !== undefined ? " (" + root.counts.inLibrary + ")" : "")
                checkable: true
                checked: !!root.viewNow.library
                onClicked: root.update({ library: !root.viewNow.library })
            }
            Repeater {
                model: root.applied
                delegate: FocusChip {
                    required property var modelData
                    required property int index
                    text: modelData.text || ""
                    exclude: !!modelData.exclude
                    onToggled: {
                        const f = root.applied.slice();
                        f[index] = Object.assign({}, f[index], { exclude: !f[index].exclude });
                        root.update({ focus: f });
                    }
                    onRemoved: {
                        const f = root.applied.slice();
                        f.splice(index, 1);
                        root.update({ focus: f });
                    }
                }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignTop | (root.compact ? Qt.AlignLeft : Qt.AlignRight)
            Layout.fillWidth: root.compact
            spacing: Kirigami.Units.smallSpacing
            OptionsMenuButton {
                id: sortButton
                text: "Sort by " + (root.sorts.find(s => s.value === root.sortNow) || root.sorts[0]).text.toLowerCase()
                showDirection: true
                ascending: root.ascending
                sections: [{ id: "sort", title: "SORT BY", options: root.sorts.map(s => ({
                    text: s.text, value: s.value, selected: s.value === root.sortNow,
                    ascending: s.value === root.sortNow ? root.ascending : undefined })) }]
                toggles: root.recordings ? [{ text: "Only complete performances", value: "complete", checked: root.onlyComplete }] : []
                onChosen: (section, value) => {
                    if (value === root.sortNow)
                        root.update({ ascending: !root.ascending });
                    else
                        root.update({ sort: value, ascending: undefined });
                }
                onOptionToggled: value => root.update({ complete: !root.onlyComplete })
            }
            Kirigami.SearchField {
                id: filterField
                Layout.fillWidth: root.compact
                Layout.preferredWidth: root.compact ? -1 : Kirigami.Units.gridUnit * 12
                placeholderText: "Filter"
                text: root.viewNow.text || ""
                onTextEdited: filterTimer.restart()
                onAccepted: { filterTimer.stop(); root.update({ text: text.trim() }); }
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: root.focusOpen
        visible: active
        sourceComponent: FocusPanel {
            columns: root.focusColumns
            applied: root.applied
            modes: root.modeMap
            onValueClicked: (column, value) => root.toggleValue(column, value)
            onMoreClicked: column => root.showMore(column)
            onModeChosen: (column, mode) => {
                const m = Object.assign({}, Array.isArray(root.viewNow.modes) ? {} : (root.viewNow.modes || {}));
                m[column] = mode;
                root.update({ modes: m });
            }
        }
    }

    // ---------------------------------------------------------------- albums
    ColumnLayout {
        Layout.fillWidth: true
        visible: !root.recordings
        spacing: Kirigami.Units.largeSpacing
        EmptyState {
            Layout.fillWidth: true
            visible: root.ar.discographyStatus !== undefined && root.ar.discographyStatus !== "Loaded" && root.ar.discographyStatus !== "InProgress"
                     && !!root.ar.discographyStatusText
            iconName: "dialog-warning"
            text: root.ar.discographyStatusText || ""
            hint: root.ar.discographyStatusDetail || ""
        }
        EmptyState {
            Layout.fillWidth: true
            visible: root.groups.length === 0 && !root.ar.discographyStatusText
            iconName: "media-optical-audio"
            text: root.ar.discography === undefined || root.ar.discographyLoading ? "Loading the discography…" : "Roon has no discography for this artist."
        }
        Repeater {
            model: root.groups
            delegate: ColumnLayout {
                id: group
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 2
                        text: group.modelData.title + " · " + (group.modelData.albums || []).length
                        elide: Text.ElideRight
                    }
                    Controls.ToolButton {
                        visible: (group.modelData.albums || []).length > 1
                        text: "View all"
                        onClicked: Router.window.openArtistViewAll("group", group.index)
                    }
                }
                AlbumFlowGrid {
                    Layout.fillWidth: true
                    limitRows: 2
                    rows: (group.modelData.albums || []).map(r => Object.assign({}, r, { format: Rows.cellDetail(r, true), overline: r.date || r.year || "" }))
                }
            }
        }
    }

    // ---------------------------------------------------------------- recordings
    ArtistRecordings {
        Layout.fillWidth: true
        visible: root.recordings
        ar: root.ar
    }
}
