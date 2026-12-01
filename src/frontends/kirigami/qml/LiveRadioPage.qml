import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Live Radio (survey): local stations (the Core's popular ones for her place), Roon's categories
// as chips, then the stations of the chosen one (Popular by default). A station plays on a click.
Kirigami.ScrollablePage {
    id: pg
    title: "Live Radio"
    property var navArgs: ({})
    property string category: ""
    function reload() {
        Roon.loadList("radiocategories");
        Roon.loadList("liveradio", category !== "" ? { category: category } : {});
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
    readonly property var local: localRows.count > 0 ? snapLocal.items : ((Roon.home && Roon.home.stations) || [])
    readonly property var recent: snapRecent.items
    function loadLocal() {
        Roon.muse("liveRadioLanguages", { radius: radius });
        const a = { radius: radius };
        if (langs.length > 0)
            a.languages = langs;
        Roon.loadList("localradio", a);
    }
    RowSnapshot { id: snapLocal; rows: pg.localRows }
    RowSnapshot { id: snapRecent; rows: pg.recentRows }
    readonly property string categoryTitle: {
        for (let i = 0; i < cats.count; i++) {
            const c = cats.get(i);
            if (c.key === category)
                return c.title;
        }
        return "Popular";
    }
    RowSnapshot { id: snap; rows: pg.rows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }

    Component.onCompleted: {
        Roon.loadHome();
        reload();
        loadLocal();
        Roon.loadList("recentradio");
    }
    Connections {
        target: Roon
        function onConnectionChanged() { if (Roon.internalLink === "connected") pg.reload(); }
    }

    ColumnLayout {
        width: pg.width - Kirigami.Units.largeSpacing * 2
        spacing: Kirigami.Units.gridUnit

        GridLayout {
            Layout.fillWidth: true
            columns: pg.width < Kirigami.Units.gridUnit * 30 ? 1 : 2
            Controls.Label {
                Layout.fillWidth: true
                text: pg.rows.count > 0 ? Ui.plural(pg.rows.count, "station") + " · " + pg.categoryTitle : ""
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
            }
            Kirigami.SearchField {
                id: filterField
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.fillWidth: pg.width < Kirigami.Units.gridUnit * 30
                Layout.preferredWidth: Kirigami.Units.gridUnit * 12
                placeholderText: "Filter"
            }
        }

        // Local stations: radius and languages, then big logo tiles.
        RowLayout {
            Layout.fillWidth: true
            visible: pg.category === "" && filterField.text === ""
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Local stations"; elide: Text.ElideRight }
            Controls.ComboBox {
                id: radiusBox
                model: pg.radii.map(r => r + (pg.metric ? " kilometer radius" : " mile radius"))
                currentIndex: Math.max(0, pg.radii.indexOf(pg.radius))
                onActivated: index => { pg.radius = pg.radii[index]; pg.loadLocal(); }
                Controls.ToolTip.text: "Local stations radius"
                Controls.ToolTip.visible: hovered
            }
            Controls.ToolButton {
                id: langButton
                icon.name: "preferences-desktop-locale"
                text: "Languages"
                display: pg.width < Kirigami.Units.gridUnit * 30 ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                onClicked: langMenu.popup(langButton, 0, langButton.height)
                SheetMenu {
                    id: langMenu
                    Instantiator {
                        model: (Roon.liveRadio && Roon.liveRadio.languages) || []
                        delegate: Controls.MenuItem {
                            required property var modelData
                            readonly property string code: String(modelData.code || modelData.id || modelData.tag || modelData.name || modelData)
                            text: String(modelData.name || modelData.title || modelData.native || modelData)
                            checkable: true
                            checked: pg.langs.indexOf(code) >= 0
                            onTriggered: { pg.langs = checked ? pg.langs.concat([code]) : pg.langs.filter(x => x !== code); pg.loadLocal(); }
                        }
                        onObjectAdded: (i, o) => langMenu.insertItem(i, o)
                        onObjectRemoved: (i, o) => langMenu.removeItem(o)
                    }
                }
            }
        }
        Shelf {
            id: localShelf
            Layout.fillWidth: true
            title: ""
            visible: pg.local.length > 0 && pg.category === "" && filterField.text === ""
            itemWidth: Kirigami.Units.gridUnit * 9
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 4.5
            model: pg.local
            delegate: AlbumCell {
                required property var modelData
                width: localShelf.itemWidth
                imageKey: modelData.image || ""
                title: modelData.title || ""
                subtitle: modelData.subtitle || ""
                detail: modelData.detail || ""
                fallbackIcon: "radio"
                menuKind: "station"
                menuOid: modelData.oid || ""
                menuContext: "stationPage"
                menuKey: modelData.key || ""
                playable: true
                onClicked: Roon.activateRow(modelData)
                onPlayClicked: Roon.activateRow(modelData)
            }
        }

        Shelf {
            id: recentShelf
            Layout.fillWidth: true
            title: "Recently played"
            visible: pg.recent.length > 0 && pg.category === "" && filterField.text === ""
            itemWidth: Kirigami.Units.gridUnit * 9
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 4.5
            model: pg.recent
            delegate: AlbumCell {
                required property var modelData
                width: recentShelf.itemWidth
                imageKey: modelData.image || ""
                title: modelData.title || ""
                subtitle: modelData.subtitle || ""
                detail: modelData.detail || ""
                fallbackIcon: "radio"
                menuKind: "station"
                menuOid: modelData.oid || ""
                menuContext: "stationPage"
                menuKey: modelData.key || ""
                playable: true
                onClicked: Roon.activateRow(modelData)
                onPlayClicked: Roon.activateRow(modelData)
            }
        }

        // Categories.
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            visible: pg.cats.count > 0
            Kirigami.Heading { level: 2; text: "Categories" }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Chip {
                    text: "Popular"
                    closable: false
                    checkable: true
                    checked: pg.category === ""
                    onClicked: { pg.category = ""; Roon.loadList("liveradio"); }
                }
                Repeater {
                    model: pg.cats
                    delegate: Kirigami.Chip {
                        required property var model
                        text: model.title || ""
                        closable: false
                        checkable: true
                        checked: pg.category === (model.key || "")
                        onClicked: { pg.category = model.key || ""; Roon.loadList("liveradio", { category: pg.category }); }
                    }
                }
            }
        }

        // Stations.
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            visible: snap.items.length > 0
            Kirigami.Heading { level: 2; text: pg.category === "" ? "Popular stations" : pg.categoryTitle }
            GridLayout {
                id: stationGrid
                Layout.fillWidth: true
                readonly property int cols: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * 10)))
                columns: cols
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: snap.items
                    delegate: AlbumCell {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        imageKey: modelData.image || ""
                        title: modelData.title || ""
                        subtitle: modelData.subtitle || ""
                        detail: modelData.detail || ""
                        fallbackIcon: "radio"
                        menuKind: "station"
                        menuOid: modelData.oid || ""
                        menuContext: "stationPage"
                menuKey: modelData.key || ""
                        playable: true
                        onClicked: Roon.activateRow(modelData)
                        onPlayClicked: Roon.activateRow(modelData)
                    }
                }
            }
        }

        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            visible: snap.items.length === 0 && !pg.rows.loading
            iconName: "radio"
            text: filterField.text !== "" ? "No stations match “" + filterField.text + "”" : "No stations"
            hint: filterField.text !== "" ? "" : "Roon has no stations in this category."
        }
    }
}
