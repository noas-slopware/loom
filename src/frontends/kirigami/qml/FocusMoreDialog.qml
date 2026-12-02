import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Focus list dialogs (focus_list, LB-17, LB-25, LB-26, LB-29): menu_focus_genres, _composers, _performers,
// _production, _labels, _storage, _countries, _birth_places, _death_places, _periods, _forms, _instrumentations, _tags and
// the quality dialogs (Format, Sample rate, Bit depth, Channels). The heading is the column's `dialogTitle`, a "Filter"
// input narrows the rows, each row is "name (count)" with the applied ones marked, "Done" closes it.
//  Genres: a "Sort by library" / "Sort alphabetically" dropdown and an expandable tree (the arrow asks genreTree {name}).
//  Sample rate: "Restrict lossy files to bitrate" with a minimum, a maximum and a clear link on each.
// The year, import date and number dialogs are FocusYearDialog, FocusImportDialog and FocusNumberDialog.
SheetDialog {
    id: root
    property var column: ({})
    property var applied: []
    property string genreSort: "library"   // library (Roon's order) | alpha
    property var expanded: ({})            // genre name -> true
    property var tree: ({})                // genre name -> [{name, albums, artists, subgenreCount, expandable}]
    property var modes: ({})               // the page's column -> "all" | "any" (And / Or of dialog_minifocus_list)
    signal valueClicked(var column, var value)
    signal modeChosen(string column, string mode)
    signal rangeChosen(string columnId, string id, string text, var extra)
    signal cleared(string columnId)

    readonly property string modeNow: modes[column.id] || column.mode || (column.id === "labels" ? "any" : "all")
    readonly property bool remote: column.more === "remote"
    readonly property bool isGenres: column.id === "genres"
    // Roon's "Focus on tags": whose tags (My Tags, another profile) and "Shared Tags" (the global ones).
    readonly property bool isTags: String(column.id || "").toLowerCase().endsWith("tags")
    property string tagProfile: ""
    property bool sharedTags: false
    readonly property var otherProfiles: (Roon.profiles || []).filter(p => p.id !== Roon.profileId)
    function reload(text) {
        if (isTags && (tagProfile !== "" || sharedTags))
            Roon.muse("focusMore", { column: column.id, filter: text, tagProfile: tagProfile, sharedTags: sharedTags });
        else
            Roon.loadFocusMore(column.id, text);
    }
    readonly property bool hasBitrate: column.id === "samplerate" && !!column.bitrate && column.bitrate.max > 0
    readonly property var rawRows: remote ? ((Roon.focusMore.column === column.id ? Roon.focusMore.rows : null) || []) : (column.all || column.values || [])
    readonly property bool loading: remote && (Roon.focusMore.column !== column.id || !!Roon.focusMore.loading)
    readonly property string needle: search.text.trim().toLowerCase()
    readonly property var rows: {
        let list = rawRows;
        if (!remote && needle !== "")
            list = list.filter(r => String(r.text || "").toLowerCase().indexOf(needle) >= 0);
        if (isGenres && genreSort === "alpha")
            list = list.slice().sort((a, b) => {
                const c = String(a.text || "").localeCompare(String(b.text || ""));
                return c !== 0 ? c : ((b.count || 0) - (a.count || 0));
            });
        return list;
    }
    // The genres as a tree: each row, then its sub-genres when it is open.
    readonly property var flat: {
        const out = [];
        const walk = (items, depth) => {
            for (const r of items) {
                out.push({ row: r, depth: depth, open: !!expanded[r.id] });
                if (expanded[r.id] && tree[r.id])
                    walk(tree[r.id].map(s => ({ id: s.name, text: s.name, count: s.albums, expandable: s.expandable })), depth + 1);
            }
        };
        walk(rows, 0);
        return out;
    }
    function isApplied(v) { return applied.some(f => f.column === column.id && f.id === v.id); }
    function toggleOpen(r) {
        const e = Object.assign({}, expanded);
        e[r.id] = !e[r.id];
        expanded = e;
        if (e[r.id] && !tree[r.id])
            Roon.muse("genreTree", { name: r.id });
    }
    Connections {
        target: Roon
        function onGenreTreeChanged() {
            const g = Roon.genreTree || ({});
            if (g.name && g.subgenres) {
                const t = Object.assign({}, root.tree);
                t[g.name] = g.subgenres;
                root.tree = t;
            }
        }
    }
    function prepare() {
        search.text = "";
        expanded = ({});
        const b = applied.find(f => f.column === "bitrate");
        minRate.text = b && b.min > 0 ? String(b.min) : "";
        maxRate.text = b && b.max > 0 ? String(b.max) : "";
        tagProfile = "";
        sharedTags = false;
        if (remote)
            Roon.loadFocusMore(column.id, "");
    }
    onAboutToShow: prepare()

    title: column.dialogTitle || column.title || "Focus"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [doneAction]
    readonly property Kirigami.Action doneAction: Kirigami.Action {
        text: "Done"
        icon.name: "dialog-ok"
        onTriggered: {
            if (root.hasBitrate) {
                const lo = parseInt(minRate.text) || 0, hi = parseInt(maxRate.text) || 0;
                const cur = root.applied.find(f => f.column === "bitrate");
                if (lo > 0 || hi > 0)
                    root.rangeChosen("bitrate", "bitrate", "Lossy " + (lo > 0 && hi > 0 ? lo + " - " + hi : hi > 0 ? "≤ " + hi : lo + "+") + " kbps", { min: lo, max: hi });
                else if (cur)
                    root.cleared("bitrate");
            }
            root.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            Kirigami.SearchField {
                id: search
                Layout.fillWidth: true
                placeholderText: "Filter"
                onTextChanged: if (visible && root.remote) searchTimer.restart()
                Timer { id: searchTimer; interval: 300; onTriggered: root.reload(search.text.trim()) }
            }
            Controls.ToolButton {
                id: modeBtn
                visible: !!root.column.multi
                icon.name: root.modeNow === "any" ? "merge" : "view-list-details"
                text: root.modeNow === "any" ? "Match any" : "Match all"
                onClicked: modeMenu.popup(modeBtn, 0, modeBtn.height)
                SheetMenu {
                    id: modeMenu
                    Controls.MenuItem { text: "Match all"; checkable: true; checked: root.modeNow === "all"; onTriggered: root.modeChosen(root.column.id, "all") }
                    Controls.MenuItem { text: "Match any"; checkable: true; checked: root.modeNow === "any"; onTriggered: root.modeChosen(root.column.id, "any") }
                }
            }
            Controls.ToolButton {
                id: genreSortBtn
                visible: root.isGenres
                icon.name: "view-sort"
                text: root.genreSort === "alpha" ? "Sort alphabetically" : "Sort by library"
                onClicked: genreSortMenu.popup(genreSortBtn, 0, genreSortBtn.height)
                SheetMenu {
                    id: genreSortMenu
                    Controls.MenuItem { text: "Sort by library"; checkable: true; checked: root.genreSort === "library"; onTriggered: root.genreSort = "library" }
                    Controls.MenuItem { text: "Sort alphabetically"; checkable: true; checked: root.genreSort === "alpha"; onTriggered: root.genreSort = "alpha" }
                }
            }
        }
        // Tags: the whose-tags dropdown and the Shared Tags switch.
        RowLayout {
            visible: root.isTags
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.smallSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.largeSpacing
            Controls.ComboBox {
                id: whose
                Layout.fillWidth: true
                textRole: "text"
                valueRole: "id"
                model: [{ id: "", text: "My Tags" }].concat(root.otherProfiles.map(p => ({ id: p.id, text: p.name })))
                currentIndex: Math.max(0, model.findIndex(m => m.id === root.tagProfile))
                onActivated: { root.tagProfile = currentValue; root.reload(search.text.trim()); }
                Accessible.name: "Whose tags"
            }
            Controls.Switch {
                text: "Shared Tags"
                checked: root.sharedTags
                onToggled: { root.sharedTags = checked; root.reload(search.text.trim()); }
            }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 22, Math.max(Kirigami.Units.gridUnit * 6, contentHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.isGenres ? root.flat : root.rows.map(r => ({ row: r, depth: 0, open: false }))
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: item
                required property var modelData
                readonly property var r: modelData.row
                readonly property bool on: root.isApplied(r)
                width: ListView.view.width
                leftPadding: Kirigami.Units.largeSpacing + modelData.depth * Kirigami.Units.gridUnit * 1.5
                rightPadding: Kirigami.Units.gridUnit * 1.5
                enabled: !r.disabled
                highlighted: on
                onClicked: root.valueClicked(root.column, r)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.ToolButton {
                        visible: root.isGenres && (item.modelData.depth === 0 || item.r.expandable !== false)
                        icon.name: item.modelData.open ? "arrow-down" : "arrow-right"
                        text: item.modelData.open ? "Collapse" : "Expand"
                        display: Controls.AbstractButton.IconOnly
                        implicitWidth: Kirigami.Units.iconSizes.medium
                        implicitHeight: Kirigami.Units.iconSizes.medium
                        onClicked: root.toggleOpen(item.r)
                    }
                    Kirigami.Icon {
                        visible: item.on
                        source: "checkmark"
                        isMask: true
                        color: Kirigami.Theme.highlightedTextColor
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (item.r.text || "") + (item.r.count !== undefined && item.r.count >= 0 ? " (" + item.r.count + ")" : "")
                        elide: Text.ElideRight
                        font.weight: item.on ? Font.Bold : Font.Normal
                        color: item.on ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                }
            }
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: list.count === 0
                text: root.loading ? "Loading…" : (root.column.empty || "Nothing matches.")
            }
        }

        // Sample rate: "Restrict lossy files to bitrate".
        ColumnLayout {
            visible: root.hasBitrate
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Restrict lossy files to bitrate"; font.weight: Font.DemiBold }
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.TextField {
                    id: minRate
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    placeholderText: root.column.bitrate ? String(root.column.bitrate.min) : ""
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 99999 }
                }
                Controls.ToolButton {
                    icon.name: "edit-clear"; text: "Clear minimum"; display: Controls.AbstractButton.IconOnly
                    enabled: minRate.text !== ""
                    onClicked: minRate.text = ""
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
                }
                Controls.Label { text: "-" }
                Controls.TextField {
                    id: maxRate
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    placeholderText: root.column.bitrate ? String(root.column.bitrate.max) : ""
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 99999 }
                }
                Controls.ToolButton {
                    icon.name: "edit-clear"; text: "Clear maximum"; display: Controls.AbstractButton.IconOnly
                    enabled: maxRate.text !== ""
                    onClicked: maxRate.text = ""
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
                }
                Controls.Label { text: "kbps"; color: Kirigami.Theme.disabledTextColor }
            }
        }
    }
}
