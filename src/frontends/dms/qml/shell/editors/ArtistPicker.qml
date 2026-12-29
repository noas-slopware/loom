import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's popup_artist_picker ("Choose artist": Library::GetPerformersByKeyNameMatchRequest for the filter text, call
// artistPicker {filter} into the artistPicker prop) and popup_create_artist ("Create artist", "Name", "Invalid artist name"). picked({id, name, image})
// for an artist of the library, picked({name}) for one made here.
LoomDialog {
    id: root
    signal picked(var performer)
    readonly property var rows: Roon.artistPicker.rows || []
    heading: "Choose artist"
    dialogWidth: 480
    function begin() { filter.text = ""; Roon.muse("artistPicker", { filter: "" }); open(); filter.forceActiveFocus(); }
    onClosed: Roon.muse("artistPickerClear")
    DSearchField { id: filter; width: parent.width; placeholderText: "Filter"; onTextEdited: delay.restart(); Timer { id: delay; interval: 300; onTriggered: Roon.muse("artistPicker", { filter: filter.text.trim() }) } }
    DListView {
        width: parent.width
        height: Math.min(360, Math.max(48, contentHeight))
        clip: true
        spacing: 2
        model: root.rows
        delegate: ListRow {
            id: ar
            required property var modelData
            required property int index
            width: ListView.view.width
            height: 52
            onClicked: { root.close(); root.picked({ id: ar.modelData.key, name: ar.modelData.name, image: ar.modelData.image }); }
            CoverArt { id: av; width: 36; height: 36; circle: true; anchors.verticalCenter: parent.verticalCenter; imageKey: ar.modelData.image || ""; placeholderIcon: "person"; requestSize: 72 }
            Column {
                anchors.left: av.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: ar.modelData.name || "" }
                LineText { width: parent.width; visible: !!ar.modelData.subtitle; text: ar.modelData.subtitle || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            }
        }
    }
    buttons: [
        LoomButton { variant: "text"; iconName: "person_add"; text: "Create artist"; onClicked: { create.get().name = filter.text.trim(); create.get().error = ""; create.get().open(); } },
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
    ]
    Lazy {
        id: create
        LoomDialog {
            id: create
            property alias name: createName.text
            property alias error: createErr.text
            heading: "Create artist"
            LoomTextField { id: createName; width: parent.width; labelText: "Name"; onAccepted: create.ok() }
            LineText { id: createErr; visible: text !== ""; color: Style.error }
            function ok() { const n = createName.text.trim(); if (n === "") { createErr.text = "Invalid artist name"; return; } create.close(); root.close(); root.picked({ name: n }); }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: create.close() },
                LoomButton { variant: "filled"; text: "Create"; onClicked: create.ok() }
            ]
        }
    }
}
