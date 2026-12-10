import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Live Radio's station lists, two things in one page because Main has one route for them ("radiostations"):
//  1. View-all (SV-54): args {section: recent | local | popular | categorylocal | categorystations, title, ...}. The section's
//     title, a station grid, the Filter box (/) and, where Roon has one, the section's "Sort by" dropdown (SV-55).
//  2. The category page (SV-65): args {category: <category key>, title}. The category's name, then "Local stations" (sort,
//     More), "Categories" (cards; "Locations" lists its places this way) and "Stations" (sort, More: "<category name> stations").
// Opened with Router.window.go("radiostations", args) from another page; from this page it pushes itself (Main's go() would
// answer "already there").
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    readonly property var args: navArgs || ({})
    readonly property string section: args.section || ""
    readonly property bool isCategory: section === ""
    readonly property string categoryKey: String(args.category || "")
    readonly property var cat: Roon.radioCategory || ({})
    readonly property bool catMine: !isCategory || String(cat.key || "") === categoryKey || categoryKey === ""
    readonly property string catName: (catMine && cat.name) ? cat.name : (args.title || "Category")
    readonly property bool wide: width >= Kirigami.Units.gridUnit * 40
    // Measured on the page's column (body), not the page: the page's width also holds the scroll bar, so a short row's tiles
    // came out wider than a full row's and the shelves' columns did not line up.
    readonly property int cols: Math.max(2, Math.floor(body.width / (Kirigami.Units.gridUnit * 10)))
    // One tile's width: a row with fewer stations than columns keeps the size of a full row, it does not stretch.
    readonly property real cellW: (body.width - Kirigami.Units.largeSpacing * (cols - 1)) / cols

    readonly property string sectionTitle: section === "recent" ? "Recently played"
        : section === "local" || section === "categorylocal" ? "Local stations"
        : section === "popular" ? "Popular stations"
        : section === "categorystations" ? (args.title || "Stations") : ""
    title: isCategory ? catName : sectionTitle

    // The list behind each view-all section, and which sort dropdown it has.
    readonly property string listName: section === "recent" ? "recentradio" : section === "local" ? "localradio"
        : section === "popular" ? "liveradio" : section === "categorylocal" ? "radiocategorylocal" : "radiocategorystations"
    readonly property string sortMode: section === "local" || section === "categorylocal" ? "local" : section === "recent" ? "" : "popular"
    readonly property var allRows: Roon.list(listName)
    readonly property var localRows: Roon.list("radiocategorylocal")
    readonly property var childRows: Roon.list("radiocategorychildren")
    readonly property var stationRows: Roon.list("radiocategorystations")
    readonly property var status: Roon.modelStatus["list:" + listName]
    readonly property bool failed: !isCategory && !!status && status.failed === true

    function load() {
        if (isCategory) {
            if (categoryKey === "")
                return;
            Roon.muse("radioCategoryOpen", { key: categoryKey });
            Roon.loadList("radiocategorylocal", { category: categoryKey, ordering: "location" });
            Roon.loadList("radiocategorychildren", { category: categoryKey });
            Roon.loadList("radiocategorystations", { category: categoryKey });
        } else if (section === "recent") {
            Roon.loadList("recentradio");
        } else if (section === "local") {
            const a = { radius: Number(args.radius) || 50 };
            if ((args.languages || []).length > 0)
                a.languages = args.languages;
            Roon.loadList("localradio", a);
        } else if (section === "popular") {
            Roon.loadList("liveradio");
        } else if (categoryKey !== "") {
            Roon.loadList(listName, section === "categorylocal" ? { category: categoryKey, ordering: "location" } : { category: categoryKey });
        }
    }
    function reload() { load(); }
    onNavArgsChanged: Qt.callLater(load)
    Component.onDestruction: if (isCategory) Roon.muse("radioCategoryClose")
    function activateFilter() { filterField.forceActiveFocus(); }
    // Opens another one of these pages on top of this one.
    // (Created at run time: a page may not name its own type.)
    function openList(a) {
        if (!Router.window)
            return;
        const comp = Qt.createComponent(Qt.resolvedUrl("RadioStationsPage.qml"));
        if (comp.status === Component.Ready)
            Router.window.pushNav(comp, "radiostations", a);
    }

    // Screenshot hooks ("radiostations@shotSection@local"): the page's own view-all sections without a category.
    function shotCategory() { navArgs = { category: String(Roon.radioCategory.key || ""), title: "Music" }; }
    function shotSection(s) { navArgs = { section: s || "popular" }; }

    RowSnapshot { id: snapAll; rows: pg.allRows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }
    RowSnapshot { id: snapLocal; rows: pg.localRows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }
    RowSnapshot { id: snapChildren; rows: pg.childRows; filter: filterField.text; fields: ["title", "description"] }
    RowSnapshot { id: snapStations; rows: pg.stationRows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }
    readonly property var allItems: { sorter.signature; return sorter.visible ? sorter.apply(snapAll.items) : snapAll.items; }
    readonly property var localItems: { sortLocalHdr.signature; return sortLocalHdr.apply(snapLocal.items); }
    readonly property var stationItems: { sortStationsHdr.signature; return sortStationsHdr.apply(snapStations.items); }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.leftMargin: Kirigami.Units.smallSpacing
                Layout.fillWidth: true
                text: pg.isCategory ? "" : Ui.plural(pg.allRows.count, "station")
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
            }
            StationSort {
                id: sorter
                visible: !pg.isCategory && pg.sortMode !== ""
                mode: pg.sortMode === "local" ? "local" : "popular"
            }
            Kirigami.SearchField {
                id: filterField
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.wide ? 14 : 9)
                placeholderText: "Filter"
            }
        }
    }
    // One section of stations: heading, optional sort and More, a grid of cells.
    component StationGrid: GridLayout {
        id: grid
        property var rows: []
        property int limit: 0
        Layout.fillWidth: true
        columns: pg.cols
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.largeSpacing
        Repeater {
            model: grid.limit > 0 ? grid.rows.slice(0, grid.limit) : grid.rows
            delegate: StationCell {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.maximumWidth: pg.cellW
                Layout.alignment: Qt.AlignTop
                row: modelData
            }
        }
    }

    ColumnLayout {
        id: body
        width: pg.width - Kirigami.Units.largeSpacing * 2
        spacing: Kirigami.Units.largeSpacing * 1.5

        // ---- view-all
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: pg.failed
            type: Kirigami.MessageType.Warning
            text: pg.status && pg.status.network ? "Can't load stations. Please check your network connection." : "Can't load stations."
            actions: [ Kirigami.Action { text: "Reload page"; icon.name: "view-refresh"; onTriggered: pg.load() } ]
        }
        StationGrid {
            visible: !pg.isCategory
            rows: pg.allItems
        }
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !pg.isCategory && pg.allRows.loading && pg.allRows.count === 0
            running: visible
        }
        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            visible: !pg.isCategory && pg.allItems.length === 0 && !pg.allRows.loading && !pg.failed
            iconName: "radio"
            text: filterField.text !== "" ? "No stations match “" + filterField.text + "”" : "No stations"
        }

        // ---- category page
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: pg.isCategory && pg.cat.failed === true && pg.catMine
            type: Kirigami.MessageType.Warning
            text: "Couldn't load this category."
            actions: [ Kirigami.Action { text: "Reload page"; icon.name: "view-refresh"; onTriggered: pg.load() } ]
        }
        ColumnLayout {
            visible: pg.isCategory
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing * 1.5
            Controls.Label {
                Layout.fillWidth: true
                visible: !!pg.cat.description && pg.catMine
                text: pg.cat.description || ""
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
            }
            // Local stations
            ColumnLayout {
                Layout.fillWidth: true
                visible: pg.localItems.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Local stations" }
                    StationSort { mode: "local"; id: sortLocalHdr }
                    Controls.ToolButton {
                        visible: pg.localItems.length > pg.cols
                        text: "More"
                        onClicked: pg.openList({ section: "categorylocal", category: pg.categoryKey, title: pg.catName })
                    }
                }
                StationGrid { rows: pg.localItems; limit: pg.cols }
            }
            // Categories (cards; "Locations" lists its places this way)
            ColumnLayout {
                Layout.fillWidth: true
                visible: snapChildren.items.length > 0
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading { level: 2; text: "Categories" }
                GridLayout {
                    Layout.fillWidth: true
                    columns: pg.cols
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: snapChildren.items
                        delegate: CategoryCard {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.maximumWidth: pg.cellW
                            Layout.alignment: Qt.AlignTop
                            imageKey: modelData.image || ""
                            title: modelData.title || ""
                            filter: filterField.text
                            onClicked: pg.openList({ category: modelData.key, title: modelData.title })
                        }
                    }
                }
            }
            // Stations
            ColumnLayout {
                Layout.fillWidth: true
                visible: pg.stationItems.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Stations" }
                    StationSort { mode: "popular"; id: sortStationsHdr }
                    Controls.ToolButton {
                        visible: pg.stationItems.length > pg.cols
                        text: "More"
                        onClicked: pg.openList({ section: "categorystations", category: pg.categoryKey, title: pg.cat.stationsTitle || (pg.catName + " stations") })
                    }
                }
                StationGrid { rows: pg.stationItems; limit: pg.cols * 2 }
            }
            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: pg.localRows.loading && pg.stationRows.loading && pg.childRows.loading
                running: visible
            }
            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: pg.localItems.length === 0 && snapChildren.items.length === 0 && pg.stationItems.length === 0
                         && !pg.localRows.loading && !pg.stationRows.loading && !pg.childRows.loading
                iconName: "radio"
                text: filterField.text !== "" ? "No stations match “" + filterField.text + "”" : "No stations"
            }
        }
    }
}
