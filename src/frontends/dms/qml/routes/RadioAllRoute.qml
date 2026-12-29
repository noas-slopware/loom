import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A Live Radio section's "More": the whole list, with the section's sort.
DFlickable {
    id: ra
    readonly property var a: win.pageEntry.args
    contentHeight: allCol.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true
    Component.onCompleted: Roon.loadList(a.list, a.args || {})
    property string sort: "popularity"
    property bool flipped: false
    RowsArray { id: allRows; source: Roon.list(ra.a.list); byName: ra.sort === "name"; reversed: ra.flipped }
    Column {
        id: allCol
        x: Style.spacingXL
        width: parent.width - Style.spacingXL * 2
        spacing: Style.spacingL
        PageHeader { title: ra.a.title || ""; subtitle: Ui.countOf(allRows.rows.length, "stations") }
        RadioSection {
            width: parent.width
            title: ""
            rows: allRows.rows
            maxRows: 0
            sortOptions: ra.a.list === "recentradio" ? [] : [{ value: "popularity", label: "Popularity" }, { value: "name", label: "Name" }]
            sortValue: ra.sort
            flipped: ra.flipped
            onSortChosen: v => ra.sort = v
            onFlip: ra.flipped = !ra.flipped
            onOpenStation: row => shellA.openStation(row)
        }
        LoadingState { visible: allRows.rows.length === 0 && !!Roon.list(ra.a.list).loading; width: parent.width }
        EmptyState { visible: allRows.rows.length === 0 && !Roon.list(ra.a.list).loading; width: parent.width; icon: "radio"; text: "No stations to show." }
    }
}
