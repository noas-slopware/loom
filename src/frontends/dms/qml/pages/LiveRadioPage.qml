import QtQuick
import QtQuick.Controls.Basic
import Loom

// Live Radio: Roon's categories as a chip row (M3E filter chips), the stations of the
// chosen one below; a click plays the station.
Item {
    id: root
    signal activated(var row)
    property string category: ""
    Component.onCompleted: { Roon.loadList("radiocategories"); Roon.loadList("liveradio"); }

    LibraryListPage {
        id: stations
        anchors.fill: parent
        anchors.topMargin: chips.height
        rows: Roon.list("liveradio")
        title: ""
        noun: "stations"
        placeholderIcon: "radio"
        emptyTitle: "No stations"
        emptyText: "Roon has no stations in this category."
        onActivated: row => root.activated(row)
    }
    Column {
        id: chips
        x: Ui.spacingXL
        width: parent.width - Ui.spacingXL * 2
        spacing: Ui.spacingM
        PageHeader { title: "Live Radio" }
        // The chip row is exactly as tall as the chips, so the stations start one header gap
        // below them, as lists do under a page header elsewhere.
        Flickable {
            width: parent.width
            height: chipRow.height
            contentWidth: chipRow.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: chipRow
                spacing: Ui.spacingS
                DChip {
                    text: "Popular"
                    selected: root.category === ""
                    onClicked: { root.category = ""; Roon.loadList("liveradio"); }
                }
                Repeater {
                    model: Roon.list("radiocategories")
                    delegate: DChip {
                        required property string key
                        required property string title
                        text: title
                        selected: root.category === key
                        onClicked: { root.category = key; Roon.loadList("liveradio", { category: key }); }
                    }
                }
            }
        }
    }
}
