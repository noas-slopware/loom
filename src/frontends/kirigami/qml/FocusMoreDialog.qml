import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Focus "View more" (survey N4), three shapes by what the column offers:
//  list      every value of the column with its count (remote columns have a search field,
//            Genres a "Sort by library / alphabetically" switch); a click applies or removes it.
//  daterange "Added in the last": From / To import dates and quick presets.
//  range     Inspector track count / disc count: one range slider.
SheetDialog {
    id: root
    property var column: ({})
    property var applied: []
    property string genreSort: "library"   // library (Roon's order) | alpha
    property int rangeLo: 1
    property int rangeHi: 20
    property string dateFrom: ""
    property string dateTo: ""
    property var modes: ({})               // the page's column -> "all" | "any" (And / Or of dialog_minifocus_list)
    signal valueClicked(var column, var value)
    signal modeChosen(string column, string mode)
    signal rangeChosen(string columnId, string id, string text, var extra)

    readonly property string mode: column.more === "daterange" ? "daterange" : column.more === "range" ? "range" : "list"
    readonly property bool remote: column.more === "remote"
    readonly property var rawRows: remote ? ((Roon.focusMore.column === column.id ? Roon.focusMore.rows : null) || []) : (column.all || column.values || [])
    readonly property bool loading: remote && (Roon.focusMore.column !== column.id || !!Roon.focusMore.loading)
    // dialog_minifocus_list's "Filter" box narrows the values already here; remote columns ask the Core instead.
    readonly property string localFilter: remote ? "" : search.text.trim().toLowerCase()
    readonly property string modeNow: modes[column.id] || column.mode || (column.id === "labels" ? "any" : "all")
    readonly property var rows: {
        const list = localFilter === "" ? rawRows : rawRows.filter(v => String(v.text || "").toLowerCase().indexOf(localFilter) >= 0);
        if (column.id !== "genres" || genreSort !== "alpha")
            return list;
        return list.slice().sort((a, b) => {
            const c = String(a.text || "").localeCompare(String(b.text || ""));
            return c !== 0 ? c : ((b.count || 0) - (a.count || 0));
        });
    }
    readonly property int loBound: column.rangeMin || 1
    readonly property int hiBound: Math.max(loBound + 1, column.rangeMax || 50)
    // The range columns: Inspector disc / track count (albums), Album count (artists, composers), Performance count (compositions).
    readonly property var rangeNames: ({ disccount: ["discs", "Discs"], albumcount: ["albums", "Albums"], reccount: ["performances", "Performances"] })
    readonly property string unit: (rangeNames[column.id] || ["tracks", "Tracks"])[0]
    readonly property bool dateOk: /^\d{4}-\d{2}-\d{2}$/.test(dateFrom) && /^\d{4}-\d{2}-\d{2}$/.test(dateTo)

    function iso(daysAgo) {
        const d = new Date(Date.now() - daysAgo * 86400000);
        return Qt.formatDate(d, "yyyy-MM-dd");
    }
    function openRange(colId, title, minV, maxV, curMin, curMax) {
        column = { id: colId, title: title, more: "range", rangeMin: minV, rangeMax: maxV };
        rangeLo = curMin > 0 ? Math.max(minV, Math.min(maxV, curMin)) : minV;
        rangeHi = curMax > 0 ? Math.max(rangeLo, Math.min(maxV, curMax)) : maxV;
        open();
    }
    function isApplied(v) { return applied.some(f => f.column === column.id && f.id === v.id); }

    title: column.title || "Focus"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: mode === "list" ? [doneAction] : [cancelAction, applyAction]
    readonly property Kirigami.Action doneAction: Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    readonly property Kirigami.Action cancelAction: Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    readonly property Kirigami.Action applyAction: Kirigami.Action {
        text: "Apply"
        icon.name: "dialog-ok-apply"
        enabled: root.mode === "range" || root.dateOk
        onTriggered: {
            if (root.mode === "daterange") {
                root.rangeChosen("added", root.dateFrom + ".." + root.dateTo, "Added " + root.dateFrom + " to " + root.dateTo, {});
            } else {
                root.rangeChosen(root.column.id, root.rangeLo + "-" + root.rangeHi,
                                 (root.rangeNames[root.column.id] || ["tracks", "Tracks"])[1] + ": " + root.rangeLo + "–" + root.rangeHi,
                                 { min: root.rangeLo, max: root.rangeHi });
            }
            root.close();
        }
    }

    onAboutToShow: {
        search.text = "";
        if (mode === "daterange") {
            const cur = applied.find(f => f.column === "added" && String(f.id).indexOf("..") >= 0);
            const parts = cur ? String(cur.id).split("..") : [];
            dateFrom = parts[0] || column.minDate || iso(365);
            dateTo = parts[1] || column.maxDate || iso(0);
            fromField.text = dateFrom;
            toField.text = dateTo;
        } else if (remote) {
            Roon.loadFocusMore(column.id, "");
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        // ---- list
        RowLayout {
            visible: root.mode === "list"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            Kirigami.SearchField {
                id: search
                Layout.fillWidth: true
                placeholderText: "Filter"
                onTextChanged: if (visible && root.remote) searchTimer.restart()
                Timer { id: searchTimer; interval: 300; onTriggered: Roon.loadFocusMore(root.column.id, search.text) }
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
                visible: root.column.id === "genres"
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
        ListView {
            id: list
            visible: root.mode === "list"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 22, Math.max(Kirigami.Units.gridUnit * 6, contentHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.mode === "list" ? root.rows : []
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                readonly property bool on: root.isApplied(modelData)
                width: ListView.view.width
                rightPadding: Kirigami.Units.gridUnit * 1.5
                enabled: !modelData.disabled
                highlighted: on
                onClicked: root.valueClicked(root.column, modelData)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        visible: row.on
                        source: "checkmark"
                        isMask: true
                        color: Kirigami.Theme.highlightedTextColor
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: row.modelData.text || ""
                        elide: Text.ElideRight
                        font.weight: row.on ? Font.Bold : Font.Normal
                        color: row.on ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                    Controls.Label {
                        visible: row.modelData.count !== undefined && row.modelData.count >= 0
                        text: row.modelData.count
                        color: row.on ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                        font.features: { "tnum": 1 }
                    }
                }
            }
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: list.count === 0
                text: root.loading ? "Loading…" : "Nothing matches."
            }
        }

        // ---- date range
        ColumnLayout {
            visible: root.mode === "daterange"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: "Filter albums imported between two dates (YYYY-MM-DD)."
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.disabledTextColor
            }
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: Kirigami.Units.largeSpacing
                Controls.Label { text: "From"; Layout.fillWidth: true; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { text: "To"; Layout.fillWidth: true; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.TextField {
                    id: fromField
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    placeholderText: "YYYY-MM-DD"
                    inputMethodHints: Qt.ImhDate | Qt.ImhNoPredictiveText
                    onTextChanged: root.dateFrom = text.trim()
                }
                Controls.TextField {
                    id: toField
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    placeholderText: "YYYY-MM-DD"
                    inputMethodHints: Qt.ImhDate | Qt.ImhNoPredictiveText
                    onTextChanged: root.dateTo = text.trim()
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: [
                        { label: "Last 30 days", days: 30 },
                        { label: "Last 6 months", days: 182 },
                        { label: "This year", days: -1 },
                        { label: "All time", days: 0 }
                    ]
                    delegate: Controls.Button {
                        required property var modelData
                        text: modelData.label
                        onClicked: {
                            const today = root.iso(0);
                            if (modelData.days === 0) {
                                fromField.text = root.column.minDate || root.iso(3650);
                                toField.text = root.column.maxDate || today;
                            } else if (modelData.days === -1) {
                                fromField.text = new Date().getFullYear() + "-01-01";
                                toField.text = today;
                            } else {
                                fromField.text = root.iso(modelData.days);
                                toField.text = today;
                            }
                        }
                    }
                }
            }
        }

        // ---- int range
        ColumnLayout {
            visible: root.mode === "range"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Heading {
                level: 3
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
                text: root.rangeLo + " – " + root.rangeHi + " " + root.unit
            }
            Controls.RangeSlider {
                id: range
                Layout.fillWidth: true
                from: root.loBound
                to: root.hiBound
                stepSize: 1
                snapMode: Controls.RangeSlider.SnapAlways
                first.value: root.rangeLo
                second.value: root.rangeHi
                first.onMoved: root.rangeLo = Math.round(first.value)
                second.onMoved: root.rangeHi = Math.round(second.value)
            }
            RowLayout {
                Layout.fillWidth: true
                Controls.Label { text: "Minimum " + root.loBound; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                Item { Layout.fillWidth: true }
                Controls.Label { text: "Maximum " + root.hiBound; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            }
        }
    }
}
