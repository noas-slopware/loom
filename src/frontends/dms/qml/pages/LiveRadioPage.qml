import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Live Radio browser (component_internetradio_browser, radiobrowser.broo:143): "Recently played",
// "Local stations" (with its radius and Roon's "Sort by" Popularity / Name / Frequency), "Categories" (cards,
// a click opens the category page) and "Popular stations" ("Sort by" Popularity / Name), each with "More"
// (the section's view-all). The language picker ("Languages", "Reset") narrows the local stations; the
// Filter ("/") narrows every section on the client. Sorts are remembered (radio_browse_*_sort[_flip]).
DFlickable {
    id: root
    signal activated(var row)
    signal openStation(var row)
    signal openCategory(var row)
    signal openAll(string list, string title, var args)
    readonly property real margin: Style.spacingXL
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Settings {
        id: sorts
        category: "liveradio"
        property string popularSort: "popularity"
        property bool popularFlip: false
        property string localSort: "frequency"
        property bool localFlip: false
        property int radius: 100
    }
    property var langs: []
    property string filterText: ""
    readonly property bool miles: Qt.locale().measurementSystem !== Locale.MetricSystem
    readonly property var radii: [25, 50, 100, 250, 500]
    function focusFilter() { filterField.open = true; }
    function loadLocal() {
        const a = { radius: sorts.radius, ordering: sorts.localSort === "popularity" ? "popular" : "location" };
        if (langs.length > 0) a.languages = JSON.parse(JSON.stringify(langs));
        Roon.loadList("localradio", a);
    }
    // Popular stations come in the Core's popularity order; "Name" sorts them here.
    // The language pick filters every list (RadioBrowseCriteria.RequireLanguages): popular, categories and local.
    function langArgs() { return langs.length > 0 ? { languages: JSON.parse(JSON.stringify(langs)) } : {}; }
    function loadPopular() { Roon.loadList("liveradio", langArgs()); }
    function loadCats() { Roon.loadList("radiocategories", langArgs()); }
    function loadAllLists() { loadLocal(); loadPopular(); loadCats(); }
    function loadLanguages() { Roon.muse("liveRadioLanguages", { radius: sorts.radius, ordering: sorts.localSort === "popularity" ? "popular" : "location" }); }
    Component.onCompleted: { Roon.loadList("recentradio"); loadCats(); loadLocal(); loadPopular(); loadLanguages(); }
    // Screenshot hooks (Main / ShellA).
    function pick(what) { if (what === "@local") localSec.more(); else if (what === "@recent") recentSec.more(); }

    RowsArray { id: recent; source: Roon.list("recentradio"); text: root.filterText }
    RowsArray { id: local; source: Roon.list("localradio"); text: root.filterText; byName: sorts.localSort === "name"; reversed: sorts.localFlip }
    RowsArray { id: cats; source: Roon.list("radiocategories"); text: root.filterText }
    RowsArray { id: popular; source: Roon.list("liveradio"); text: root.filterText; byName: sorts.popularSort === "name"; reversed: sorts.popularFlip }
    readonly property var status: Roon.modelStatus || ({})
    readonly property bool networkError: ["list:liveradio", "list:localradio", "list:radiocategories"].some(k => !!(status[k] || {}).network)
    readonly property bool allEmpty: recent.rows.length + local.rows.length + cats.rows.length + popular.rows.length === 0

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingXL
        Item {
            width: parent.width
            height: Ui.compact ? ph.height + Style.spacingS + headTools.height : Math.max(ph.height, headTools.height)
            PageHeader { id: ph; title: "Live Radio"; width: Ui.compact ? parent.width : parent.width - headTools.width }
            Row {
                id: headTools
                anchors.right: Ui.compact ? undefined : parent.right
                anchors.left: Ui.compact ? parent.left : undefined
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Ui.compact ? 0 : Style.spacingS
                spacing: Style.spacingS
                // Roon's language picker button: a world icon and the picked languages.
                LoomButton {
                    id: langBtn
                    variant: "tonal"
                    buttonHeight: Style.buttonHeightXS
                    iconName: "language"
                    text: root.langs.length ? root.langs.join(", ") : "Languages"
                    maximumWidth: 220
                    onClicked: langPop.get().open()
                    Lazy {
                        id: langPop
                        LoomPopup {
                            y: langBtn.height + Style.spacingXS
                            width: 280
                            padding: Style.spacingL
                            contentItem: Column {
                                spacing: Style.spacingS
                                Item {
                                    width: parent.width; height: Style.buttonHeightXS
                                    LineText { anchors.verticalCenter: parent.verticalCenter; text: "Languages"; font.weight: Style.fontWeightMedium }
                                    LoomButton { anchors.right: parent.right; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Reset"; enabled: root.langs.length > 0; onClicked: { root.langs = []; root.loadAllLists(); } }
                                }
                                Flow {
                                    width: parent.width
                                    spacing: Style.spacingS
                                    Repeater {
                                        model: Roon.liveRadio.languages || []
                                        delegate: LoomChip {
                                            required property var modelData
                                            readonly property string lang: typeof modelData === "string" ? modelData : modelData.name
                                            text: lang
                                            selected: root.langs.indexOf(lang) >= 0
                                            onClicked: {
                                                const i = root.langs.indexOf(lang);
                                                root.langs = i >= 0 ? root.langs.filter(l => l !== lang) : root.langs.concat([lang]);
                                                root.loadAllLists();
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                FilterField { id: filterField; text: root.filterText; onChanged: t => root.filterText = t }
            }
        }
        // Network error in place of the sections, and Roon's empty lines.
        Column {
            visible: root.networkError
            width: parent.width
            spacing: Style.spacingS
            DIcon { name: "cloud_off"; size: Style.iconSizeLarge; color: Style.onSurfaceVariant }
            LineText { text: "Network error: Please check your internet connection."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeLarge; width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        LineText {
            visible: !root.networkError && root.allEmpty && root.filterText !== ""
            text: "No stations match \"" + root.filterText + "\"."
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeLarge
        }
        LineText {
            visible: !root.networkError && root.allEmpty && root.filterText === "" && root.langs.length > 0
            text: "No stations match the current focus"
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeLarge
        }
        RadioSection {
            id: recentSec
            visible: !root.networkError && rows.length > 0
            width: parent.width
            title: "Recently played"
            rows: recent.rows
            onMore: root.openAll("recentradio", "Recently played", {})
            onOpenStation: row => root.openStation(row)
        }
        Column {
            visible: !root.networkError
            width: parent.width
            spacing: Style.spacingS
            RadioSection {
                id: localSec
                width: parent.width
                title: "Local stations"
                rows: local.rows
                sortOptions: [{ value: "popularity", label: "Popularity" }, { value: "name", label: "Name" }, { value: "frequency", label: "Frequency" }]
                sortValue: sorts.localSort
                flipped: sorts.localFlip
                onSortChosen: v => { sorts.localSort = v; root.loadLocal(); root.loadLanguages(); }
                onFlip: sorts.localFlip = !sorts.localFlip
                onMore: root.openAll("localradio", "Local stations", { radius: sorts.radius, ordering: sorts.localSort === "popularity" ? "popular" : "location", languages: root.langs })
                onOpenStation: row => root.openStation(row)
            }
            // "Local stations radius": 25 ... 500 miles (or kilometers).
            ChoiceField {
                visible: localSec.visible
                fieldWidth: 220
                options: root.radii.map(r => ({ value: r, label: r + (root.miles ? " mile radius" : " kilometer radius") }))
                value: sorts.radius
                onChoose: v => { sorts.radius = v; root.loadLocal(); root.loadLanguages(); }
            }
        }
        RadioSection {
            visible: !root.networkError && rows.length > 0
            width: parent.width
            title: "Categories"
            kind: "category"
            rows: cats.rows
            maxRows: 0
            onOpenCategory: row => root.openCategory(row)
        }
        RadioSection {
            visible: !root.networkError && rows.length > 0
            width: parent.width
            title: "Popular stations"
            rows: popular.rows
            sortOptions: [{ value: "popularity", label: "Popularity" }, { value: "name", label: "Name" }]
            sortValue: sorts.popularSort
            flipped: sorts.popularFlip
            onSortChosen: v => { sorts.popularSort = v; root.loadPopular(); }
            onFlip: sorts.popularFlip = !sorts.popularFlip
            onMore: root.openAll("liveradio", "Popular stations", root.langArgs())
            onOpenStation: row => root.openStation(row)
        }
    }
}
