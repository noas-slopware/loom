import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Live Radio (Roon's radiobrowser.broo): the language picker, then Recently played, Local stations (radius, sort, More),
// Categories (cards that open the category page) and Popular stations (sort, More). A station tile opens its page, its
// play button plays it. A network failure shows its own message in place of the sections; a language pick that leaves
// every list empty says "No stations match the current focus".
Kirigami.ScrollablePage {
    id: pg
    title: "Live Radio"
    property var navArgs: ({})
    function reload() {
        loadPopular();
        loadLocal();
        Roon.loadList("recentradio");
    }

    readonly property var rows: Roon.list("liveradio")
    readonly property var cats: Roon.list("radiocategories")
    // Local stations: the Core's list for a radius (25..500, miles or kilometres by locale) and the
    // languages chosen; with nothing chosen yet, the popular ones Home shows.
    property int radius: 50
    property var langs: []
    readonly property bool metric: Qt.locale().measurementSystem === Locale.MetricSystem
    readonly property var radii: [25, 50, 100, 250, 500]
    readonly property var localRows: Roon.list("localradio")
    readonly property var recentRows: Roon.list("recentradio")
    readonly property bool wide: width >= Kirigami.Units.gridUnit * 40
    // Measured on the page's column (body), not the page: the page's width also holds the scroll bar, so a short row's tiles
    // came out wider than a full row's and the shelves' columns did not line up.
    readonly property int cols: Math.max(2, Math.floor(body.width / (Kirigami.Units.gridUnit * 10)))
    // One tile's width: a row with fewer stations than columns keeps the size of a full row, it does not stretch.
    readonly property real cellW: (body.width - Kirigami.Units.largeSpacing * (cols - 1)) / cols
    readonly property string langText: langs.length > 0 ? langs.join(", ") : "Languages"
    readonly property var allLangs: (Roon.liveRadio && Roon.liveRadio.languages) || []

    // The pick filters every list of the page (Roon): the popular stations and the categories take `languages` too.
    function loadPopular() {
        const a = langs.length > 0 ? { languages: langs } : {};
        Roon.loadList("radiocategories", a);
        Roon.loadList("liveradio", a);
    }
    function loadLocal() {
        Roon.muse("liveRadioLanguages", { radius: radius });
        const a = { radius: radius };
        if (langs.length > 0)
            a.languages = langs;
        Roon.loadList("localradio", a);
    }
    function toggleLang(l) {
        langs = langs.indexOf(l) >= 0 ? langs.filter(x => x !== l) : langs.concat([l]);
        loadPopular();
        loadLocal();
    }
    function activateFilter() { filterField.forceActiveFocus(); }
    // Screenshot hook ("liveradio@shotLanguages"): the picker open.
    function shotLanguages() { langDialog.open(); }

    RowSnapshot { id: snapLocal; rows: pg.localRows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }
    RowSnapshot { id: snapRecent; rows: pg.recentRows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }
    RowSnapshot { id: snapPopular; rows: pg.rows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }
    RowSnapshot { id: snapCats; rows: pg.cats; filter: filterField.text; fields: ["title", "description"] }
    readonly property var homeStations: (Roon.home && Roon.home.stations) || []
    readonly property var localItems: { sortLocal.signature; return sortLocal.apply(pg.localRows.count > 0 ? snapLocal.items : pg.homeStations); }
    readonly property var popularItems: { sortPopular.signature; return sortPopular.apply(snapPopular.items); }
    readonly property var recentItems: snapRecent.items

    // Failures of the page's lists (SV-59).
    readonly property var statuses: Roon.modelStatus || ({})
    readonly property bool networkError: ["radiocategories", "liveradio", "localradio", "recentradio"].some(n => !!statuses["list:" + n] && statuses["list:" + n].network === true)
    readonly property bool loadingAny: pg.rows.loading && pg.cats.loading && pg.localRows.loading
    readonly property bool everythingEmpty: localItems.length === 0 && recentItems.length === 0 && popularItems.length === 0 && snapCats.items.length === 0
    readonly property bool focusEmpty: everythingEmpty && langs.length > 0 && filterField.text === "" && !loadingAny

    Component.onCompleted: {
        Roon.loadHome();
        reload();
    }
    Connections {
        target: Roon
        function onConnectionChanged() { if (Roon.internalLink === "connected") pg.reload(); }
    }

    // Roon's language / region picker (SV-56): "Languages" with Reset, one entry per language of the Core's list.
    SheetDialog {
        id: langDialog
        title: "Languages"
        preferredWidth: Kirigami.Units.gridUnit * 22
        standardButtons: Kirigami.Dialog.NoButton
        padding: Kirigami.Units.largeSpacing
        footerActions: [
            Kirigami.Action { text: "Reset"; icon.name: "edit-reset"; enabled: pg.langs.length > 0; onTriggered: { pg.langs = []; pg.loadPopular(); pg.loadLocal(); } }
        ]
        ColumnLayout {
            spacing: 0
            Controls.Label {
                visible: pg.allLangs.length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: "The Core has no languages for this place."
            }
            Repeater {
                model: pg.allLangs
                delegate: Controls.CheckDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    text: String(modelData)
                    checked: pg.langs.indexOf(String(modelData)) >= 0
                    onToggled: pg.toggleLang(String(modelData))
                }
            }
        }
    }

    // A row of station tiles (one row, or as many rows as it takes).
    component StationRow: GridLayout {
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
        spacing: Kirigami.Units.gridUnit

        // The page's own bar: the language picker and the filter.
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Button {
                id: langButton
                Layout.maximumWidth: pg.width * (pg.wide ? 0.5 : 0.55)
                icon.name: "globe"
                text: pg.langText
                onClicked: { Roon.muse("liveRadioLanguages", { radius: pg.radius }); langDialog.open(); }
                Controls.ToolTip.text: "Languages"
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Item { Layout.fillWidth: true }
            Kirigami.SearchField {
                id: filterField
                Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.wide ? 14 : 9)
                placeholderText: "Filter"
            }
        }

        // The network failed: that message instead of the sections.
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: pg.networkError
            type: Kirigami.MessageType.Warning
            text: "Can't load Live Radio. Please check your network connection."
            actions: [ Kirigami.Action { text: "Reload page"; icon.name: "view-refresh"; onTriggered: pg.reload() } ]
        }

        ColumnLayout {
            visible: !pg.networkError
            Layout.fillWidth: true
            spacing: Kirigami.Units.gridUnit

            // Recently played
            ColumnLayout {
                Layout.fillWidth: true
                visible: pg.recentItems.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Recently played"; elide: Text.ElideRight }
                    Controls.ToolButton {
                        visible: pg.recentItems.length > pg.cols
                        text: "More"
                        onClicked: Router.window.go("radiostations", { section: "recent" })
                    }
                }
                StationRow { rows: pg.recentItems; limit: pg.cols }
            }

            // Local stations
            ColumnLayout {
                Layout.fillWidth: true
                visible: pg.localItems.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Local stations"; elide: Text.ElideRight }
                    Controls.ComboBox {
                        id: radiusBox
                        model: pg.radii.map(r => r + (pg.metric ? " kilometer radius" : " mile radius"))
                        currentIndex: Math.max(0, pg.radii.indexOf(pg.radius))
                        onActivated: index => { pg.radius = pg.radii[index]; pg.loadLocal(); }
                        Controls.ToolTip.text: "Local stations radius"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    }
                    StationSort { id: sortLocal; mode: "local" }
                    Controls.ToolButton {
                        visible: pg.localItems.length > pg.cols
                        text: "More"
                        onClicked: Router.window.go("radiostations", { section: "local", radius: pg.radius, languages: pg.langs })
                    }
                }
                StationRow { rows: pg.localItems; limit: pg.cols }
            }

            // Categories
            ColumnLayout {
                Layout.fillWidth: true
                visible: snapCats.items.length > 0
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading { level: 2; text: "Categories" }
                GridLayout {
                    Layout.fillWidth: true
                    columns: pg.cols
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: snapCats.items
                        delegate: CategoryCard {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.maximumWidth: pg.cellW
                            Layout.alignment: Qt.AlignTop
                            imageKey: modelData.image || ""
                            title: modelData.title || ""
                            filter: filterField.text
                            onClicked: Router.window.go("radiostations", { category: modelData.key, title: modelData.title })
                        }
                    }
                }
            }

            // Popular stations
            ColumnLayout {
                Layout.fillWidth: true
                visible: pg.popularItems.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Popular stations"; elide: Text.ElideRight }
                    StationSort { id: sortPopular; mode: "popular" }
                    Controls.ToolButton {
                        visible: pg.popularItems.length > pg.cols * 2
                        text: "More"
                        onClicked: Router.window.go("radiostations", { section: "popular" })
                    }
                }
                StationRow { rows: pg.popularItems; limit: pg.cols * 2 }
            }

            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: pg.loadingAny && pg.everythingEmpty
                running: visible
            }
            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: pg.everythingEmpty && !pg.loadingAny
                iconName: "radio"
                text: pg.focusEmpty ? "No stations match the current focus"
                    : filterField.text !== "" ? "No stations match “" + filterField.text + "”" : "No stations"
                hint: pg.focusEmpty || filterField.text !== "" ? "" : "Roon has no stations here."
            }
        }
    }
}
