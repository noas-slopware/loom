import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// View all nugs search results (SV-47): Venues / Songs with their counts, the Filter, Roon's titles and empties.
DFlickable {
    id: ns
    readonly property var a: win.pageEntry.args
    property string tab: a.tab || "venues"
    property string filter: ""
    function focusFilter() { nsFilter.open = true; }
    readonly property var venues: Roon.searchView.nugsVenues || []
    readonly property var songs: Roon.searchView.nugsSongs || []
    readonly property var all: tab === "venues" ? venues : songs
    readonly property var shown: all.filter(x => filter === "" || String(x.title || "").toLowerCase().indexOf(filter.toLowerCase()) >= 0)
    contentHeight: nsCol.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true
    Column {
        id: nsCol
        x: Style.spacingXL
        width: parent.width - Style.spacingXL * 2
        spacing: Style.spacingL
        PageHeader { title: (ns.tab === "venues" ? "All show location search results for \"" : "All show song search results for \"") + (ns.a.terms || "") + "\""; titleSize: Style.fontSizeXXLarge }
        Row {
            spacing: Style.spacingM
            ConnectedButtonGroup {
                buttonHeight: Style.buttonHeightXS
                value: ns.tab
                options: [{ text: "Venues (" + ns.venues.length + ")", value: "venues" }, { text: "Songs (" + ns.songs.length + ")", value: "songs" }]
                onSelected: v => ns.tab = v
            }
            FilterField { id: nsFilter; anchors.verticalCenter: parent.verticalCenter; text: ns.filter; onChanged: t => ns.filter = t }
        }
        EmptyState {
            visible: ns.shown.length === 0
            width: parent.width
            icon: "search_off"
            text: ns.filter !== "" ? (ns.tab === "venues" ? "No venues match \"" : "No songs match \"") + ns.filter + "\"" : ns.tab === "venues" ? "No venues found." : "No songs found."
        }
        Flow {
            width: parent.width
            spacing: Style.spacingS
            Repeater {
                model: ns.shown
                delegate: LoomChip {
                    required property var modelData
                    iconName: ns.tab === "venues" ? "location_on" : "music_note"
                    text: modelData.title || ""
                    onClicked: ns.tab === "venues" ? win.navigate("nugsvenue", { venue: modelData.id || modelData.key, name: modelData.title }) : win.navigate("nugssong", { song: modelData.title })
                }
            }
        }
    }
}
