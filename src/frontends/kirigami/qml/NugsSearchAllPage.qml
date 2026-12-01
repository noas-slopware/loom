import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The view-all page of nugs search results (Roon's component_view_all_nugs_search_results, SV-47): two tabs, venues and
// songs, each with its count, a Filter box (/) that highlights what it matches, and a tile per venue or song that opens its
// shows (SV-46, SV-45). Opened with Router.window.go("nugssearch", {terms, tab: "venues" | "songs"}); the lists are
// searchView.nugsVenues / nugsSongs and the filter is client-side. The title is Roon's: All show location search results
// for "<terms>" / All show song search results for "<terms>".
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    readonly property var args: navArgs || ({})
    property string tab: "venues"
    readonly property string terms: String(args.terms || "")
    readonly property var view: Roon.searchView || ({})
    readonly property var venues: view.nugsVenues || []
    readonly property var songs: view.nugsSongs || []
    readonly property bool onVenues: tab === "venues"
    readonly property string f: filterField.text.trim().toLowerCase()
    function matches(x) { return f === "" || String(x.title || "").toLowerCase().indexOf(f) >= 0; }
    readonly property var shownVenues: venues.filter(matches)
    readonly property var shownSongs: songs.filter(matches)
    readonly property var shown: onVenues ? shownVenues : shownSongs
    readonly property string heading: onVenues ? "All show location search results for “" + terms + "”" : "All show song search results for “" + terms + "”"
    title: heading

    function reload() { if (terms !== "" && view.terms !== terms) Roon.search(terms); }
    function shotSongs() { navArgs = { terms: "Beethoven", tab: "songs" }; filterField.text = "o"; }
    function shotVenues() { navArgs = { terms: "Beethoven", tab: "venues" }; }
    function activateFilter() { filterField.forceActiveFocus(); }
    onNavArgsChanged: {
        const a = navArgs || ({});
        if (a.tab === "songs" || a.tab === "venues")
            tab = a.tab;
        Qt.callLater(reload);
    }
    function openTile(x) {
        if (onVenues)
            Router.window.go("nugsreleases", { kind: "venue", id: x.id !== undefined ? x.id : Number(x.key), name: x.title });
        else
            Router.window.go("nugsreleases", { kind: "song", song: x.title });
    }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            PageTabs {
                Layout.fillWidth: true
                tabs: [{ id: "venues", label: "Venues (" + pg.venues.length + ")" }, { id: "songs", label: "Songs (" + pg.songs.length + ")" }]
                currentId: pg.tab
                onSelected: id => pg.tab = id
            }
            Kirigami.SearchField {
                id: filterField
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * (root.compact ? 8 : 12)
                placeholderText: "Filter"
            }
        }
    }

    ColumnLayout {
        width: pg.width - Kirigami.Units.largeSpacing * 2
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 1
            text: pg.heading
            wrapMode: Text.Wrap
        }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: pg.shown
                delegate: Controls.ItemDelegate {
                    id: tile
                    required property var modelData
                    width: Math.min(implicitWidth, pg.width - Kirigami.Units.gridUnit * 2)
                    icon.name: pg.onVenues ? "mark-location" : "audio-x-generic"
                    background: Rectangle {
                        radius: Kirigami.Units.cornerRadius * 2
                        color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, tile.hovered ? 0.16 : 0.08)
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            source: tile.icon.name
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Layout.preferredWidth
                            color: Kirigami.Theme.disabledTextColor
                            isMask: true
                        }
                        HighlightLabel {
                            Layout.fillWidth: true
                            plain: tile.modelData.title || ""
                            filter: filterField.text
                            elide: Text.ElideRight
                        }
                    }
                    onClicked: pg.openTile(tile.modelData)
                }
            }
        }
        // Roon's three empties: nothing in the tab, the filter matches nothing here, nothing at all.
        Controls.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit
            visible: pg.shown.length === 0
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: pg.f === "" ? "No matches for \"" + pg.terms + "\""
                : (pg.onVenues ? pg.venues.length : pg.songs.length) === 0 ? "No matches for \"" + filterField.text + "\""
                : pg.onVenues ? "No venues match \"" + filterField.text + "\"" : "No songs match \"" + filterField.text + "\""
        }
    }
}
