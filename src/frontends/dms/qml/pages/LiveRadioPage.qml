import QtQuick
import QtQuick.Controls.Basic
import Loom

// Live Radio: Roon's categories as a chip row (M3E filter chips), the stations of the chosen one
// below; a click plays the station. Local stations (radius + languages) and Recently played sit
// in the same row; a station's ⋯ opens "Edit station".
Item {
    id: root
    signal activated(var row)
    // "" = Popular, "@local" = Local stations, "@recent" = Recently played, else a category key.
    property string category: ""
    readonly property bool local: category === "@local"
    property int radius: 100
    property bool byPopularity: false
    property var langs: []
    readonly property bool miles: Qt.locale().measurementSystem !== Locale.MetricSystem
    readonly property string listName: local ? "localradio" : category === "@recent" ? "recentradio" : "liveradio"
    readonly property var radii: [25, 50, 100, 250, 500]
    function focusFilter() { filter.open = true; }
    function load() {
        if (local) {
            const a = { radius: radius, ordering: byPopularity ? "popular" : "location" };
            if (langs.length > 0) a.languages = langs;
            Roon.loadList("localradio", a);
        } else if (category === "@recent") {
            Roon.loadList("recentradio");
        } else {
            Roon.loadList("liveradio", category === "" ? {} : { category: category });
        }
    }
    function loadLanguages() { Roon.muse("liveRadioLanguages", { radius: radius, ordering: byPopularity ? "popular" : "location" }); }
    function pick(c) {
        category = c;
        langs = [];
        if (c === "@local") loadLanguages();
        load();
    }
    Component.onCompleted: { Roon.loadList("radiocategories"); load(); }

    FilteredRows { id: filtered; source: Roon.list(root.listName); text: filterText }
    property string filterText: ""

    LibraryListPage {
        id: stations
        anchors.fill: parent
        anchors.topMargin: header.height
        rows: filtered.model
        title: ""
        noun: "stations"
        placeholderIcon: "radio"
        emptyTitle: "No stations"
        emptyText: root.filterText !== "" ? "No station matches the filter." : root.category === "@recent" ? "Stations you play show up here." : "Roon has no stations here."
        showMore: true
        onActivated: row => root.activated(row)
        onMoreRequested: (row, anchor) => Ui.itemMenu("station", row.oid || "", anchor, { context: "stationPage", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "", key: row.key || "" })
    }
    StationActions { id: actions }
    Column {
        id: header
        x: Ui.spacingXL
        width: parent.width - Ui.spacingXL * 2
        spacing: Ui.spacingM
        PageHeader { title: "Live Radio" }
        // The chip row is exactly as tall as the chips, so the stations start one header gap
        // below them, as lists do under a page header elsewhere.
        Item {
            width: parent.width
            height: chipRow.height
            Flickable {
                anchors.left: parent.left
                anchors.right: filter.left
                anchors.rightMargin: Ui.spacingM
                height: chipRow.height
                contentWidth: chipRow.width
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Row {
                    id: chipRow
                    spacing: Ui.spacingS
                    DChip { text: "Popular"; selected: root.category === ""; onClicked: root.pick("") }
                    DChip { text: "Local stations"; iconName: "location_on"; selected: root.local; onClicked: root.pick("@local") }
                    DChip { text: "Recently played"; iconName: "history"; selected: root.category === "@recent"; onClicked: root.pick("@recent") }
                    Repeater {
                        model: Roon.list("radiocategories")
                        delegate: DChip {
                            required property string key
                            required property string title
                            text: title
                            selected: root.category === key
                            onClicked: root.pick(key)
                        }
                    }
                }
            }
            FilterField {
                id: filter
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: root.filterText
                onChanged: t => root.filterText = t
            }
        }
        // Local stations: radius, ordering and languages (docs: Live Radio).
        Column {
            visible: root.local
            width: parent.width
            spacing: Ui.spacingS
            Flow {
                width: parent.width
                spacing: Ui.spacingM
                ChoiceField {
                    fieldWidth: 220
                    enabled: !root.byPopularity
                    options: root.radii.map(r => ({ value: r, label: r + (root.miles ? " mile radius" : " kilometer radius") }))
                    value: root.radius
                    onChoose: v => { root.radius = v; root.langs = []; root.loadLanguages(); root.load(); }
                }
                ConnectedButtonGroup {
                    buttonHeight: Ui.buttonHeightXS
                    value: root.byPopularity ? "popular" : "location"
                    options: [{ text: "By frequency", value: "location" }, { text: "By popularity", value: "popular" }]
                    onSelected: v => { root.byPopularity = v === "popular"; root.langs = []; root.loadLanguages(); root.load(); }
                }
            }
            Flow {
                visible: (Roon.liveRadio.languages || []).length > 0
                width: parent.width
                spacing: Ui.spacingS
                StyledText { height: Ui.buttonHeightXS; verticalAlignment: Text.AlignVCenter; text: "Languages"; color: Theme.onSurfaceVariant }
                Repeater {
                    model: Roon.liveRadio.languages || []
                    delegate: DChip {
                        required property string modelData
                        text: modelData
                        selected: root.langs.indexOf(modelData) >= 0
                        onClicked: {
                            const i = root.langs.indexOf(modelData);
                            root.langs = i >= 0 ? root.langs.filter(l => l !== modelData) : root.langs.concat([modelData]);
                            root.load();
                        }
                    }
                }
            }
        }
    }
}
