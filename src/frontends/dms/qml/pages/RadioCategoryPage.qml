import QtQuick
import QtQuick.Controls.Basic
import QtCore
import Loom

// Roon's Live Radio category page (component_internetradio_category_details, radiobrowser.broo): the
// category's name and description, then "Local stations" (Sort by, More), "Categories" (its child
// categories as cards; "Locations" lists its places this way) and "Stations" (Sort by; its More page is
// "<category> stations"). radioCategoryOpen {key} fills `radioCategory`; the sections are lists.
Flickable {
    id: root
    property string key: ""
    signal openStation(var row)
    signal openCategory(var row)
    signal openAll(string list, string title, var args)
    readonly property var c: Roon.radioCategory || ({})
    readonly property real margin: Ui.spacingXL
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}
    Settings { id: sorts; category: "liveradio"; property string localSort: "frequency"; property bool localFlip: false; property string popularSort: "popularity"; property bool popularFlip: false }
    function load() {
        if (!key) return;
        Roon.muse("radioCategoryOpen", { key: key });
        Roon.loadList("radiocategorylocal", { category: key, ordering: "location" });
        Roon.loadList("radiocategorychildren", { category: key });
        Roon.loadList("radiocategorystations", { category: key, ordering: "popular" });
    }
    onKeyChanged: load()
    Component.onCompleted: load()
    Component.onDestruction: Roon.muse("radioCategoryClose", {})
    RowsArray { id: local; source: Roon.list("radiocategorylocal"); byName: sorts.localSort === "name"; reversed: sorts.localFlip }
    RowsArray { id: kids; source: Roon.list("radiocategorychildren") }
    RowsArray { id: stations; source: Roon.list("radiocategorystations"); byName: sorts.popularSort === "name"; reversed: sorts.popularFlip }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingXL
        PageHeader { title: root.c.name || "" }
        LoadingState { visible: !!root.c.loading && !root.c.failed; width: parent.width }
        StyledText { visible: !!root.c.description; width: parent.width; text: root.c.description || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        EmptyState { visible: !!root.c.failed; width: parent.width; icon: "error"; text: "Error loading content" }
        RadioSection {
            width: parent.width
            title: "Local stations"
            rows: local.rows
            sortOptions: [{ value: "popularity", label: "Popularity" }, { value: "name", label: "Name" }, { value: "frequency", label: "Frequency" }]
            sortValue: sorts.localSort
            flipped: sorts.localFlip
            onSortChosen: v => { sorts.localSort = v; Roon.loadList("radiocategorylocal", { category: root.key, ordering: v === "popularity" ? "popular" : "location" }); }
            onFlip: sorts.localFlip = !sorts.localFlip
            onMore: root.openAll("radiocategorylocal", "Local stations", { category: root.key, ordering: "location" })
            onOpenStation: row => root.openStation(row)
        }
        RadioSection {
            width: parent.width
            title: "Categories"
            kind: "category"
            rows: kids.rows
            maxRows: 0
            onOpenCategory: row => root.openCategory(row)
        }
        RadioSection {
            width: parent.width
            title: "Stations"
            rows: stations.rows
            sortOptions: [{ value: "popularity", label: "Popularity" }, { value: "name", label: "Name" }]
            sortValue: sorts.popularSort
            flipped: sorts.popularFlip
            onSortChosen: v => sorts.popularSort = v
            onFlip: sorts.popularFlip = !sorts.popularFlip
            onMore: root.openAll("radiocategorystations", root.c.stationsTitle || ((root.c.name || "") + " stations"), { category: root.key, ordering: "popular" })
            onOpenStation: row => root.openStation(row)
        }
    }
}
