import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

LibraryListPage {
    id: myRadioList
    FilteredRows { id: myRadioFiltered; source: Roon.list("myliveradio") }
    StationActions { id: myStationActions; onBrowse: win.navigate("liveradio", {}); onToast: text => snackbar.show(text) }
    function openAddStation() { myStationActions.add(); }
    function focusFilter() { myRadioFiltered.focusRequested(); }
    function openStationEdit(key) { myStationActions.edit(key); }
    showMore: true
    onMoreRequested: (row, anchor) => Ui.itemMenu("station", row.oid || "", anchor, { context: "stationPage", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "", key: row.key || "" })
    rows: myRadioFiltered.model; title: "My Live Radio"; noun: "stations"; placeholderIcon: "podcasts"
    emptyTitle: "You have no radio stations"; emptyText: ""
    emptyActionText: "Browse Live Radio"; onEmptyAction: win.navigate("liveradio", {})
    headerExtra: Component {
        Row {
            spacing: Style.spacingS
            LoomButton { variant: "tonal"; iconName: "add"; text: "Add station"; buttonHeight: Style.buttonHeightS; onClicked: addOrBrowse.get().open() }
            Lazy { id: addOrBrowse; AddOrBrowseDialog { onBrowse: win.navigate("liveradio", {}); onManual: myStationActions.add() } }
            FilterField {
                id: myRadioFilterField
                anchors.verticalCenter: parent.verticalCenter; text: myRadioFiltered.text; onChanged: t => myRadioFiltered.text = t
                Connections { target: myRadioFiltered; function onFocusRequested() { myRadioFilterField.open = true; } }
            }
        }
    }
    Component.onCompleted: Roon.loadList("myliveradio")
    onActivated: row => win.activate(row)
}
