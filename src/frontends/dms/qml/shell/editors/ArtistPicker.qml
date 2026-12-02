import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's popup_artist_picker ("Choose artist": Library::GetPerformersByKeyNameMatchRequest for the filter text, call
// artistPicker {filter} into the artistPicker prop) and popup_create_artist ("Create artist", "Name", "Invalid artist name"). picked({id, name, image})
// for an artist of the library, picked({name}) for one made here.
DDialog {
    id: root
    signal picked(var performer)
    readonly property var rows: Roon.artistPicker.rows || []
    heading: "Choose artist"
    dialogWidth: 480
    function begin() { filter.text = ""; Roon.muse("artistPicker", { filter: "" }); open(); filter.focusAndSelect(); }
    onClosed: Roon.muse("artistPickerClear")
    DTextField { id: filter; width: parent.width; placeholder: "Filter"; onEdited: delay.restart(); Timer { id: delay; interval: 300; onTriggered: Roon.muse("artistPicker", { filter: filter.text.trim() }) } }
    ListView {
        width: parent.width
        height: Math.min(360, Math.max(48, contentHeight))
        clip: true
        spacing: 2
        model: root.rows
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        delegate: ListRow {
            id: ar
            required property var modelData
            required property int index
            width: ListView.view.width
            height: 52
            onClicked: { root.close(); root.picked({ id: ar.modelData.key, name: ar.modelData.name, image: ar.modelData.image }); }
            CoverArt { id: av; width: 36; height: 36; circle: true; anchors.verticalCenter: parent.verticalCenter; imageKey: ar.modelData.image || ""; placeholderIcon: "person"; requestSize: 72 }
            Column {
                anchors.left: av.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: ar.modelData.name || "" }
                StyledText { width: parent.width; visible: !!ar.modelData.subtitle; text: ar.modelData.subtitle || ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            }
        }
    }
    buttons: [
        DButton { variant: "text"; iconName: "person_add"; text: "Create artist"; onClicked: { createName.text = filter.text.trim(); createErr.text = ""; create.open(); } },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
    ]
    DDialog {
        id: create
        heading: "Create artist"
        DTextField { id: createName; width: parent.width; label: "Name"; onAccepted: create.ok() }
        StyledText { id: createErr; visible: text !== ""; color: Theme.error }
        function ok() { const n = createName.text.trim(); if (n === "") { createErr.text = "Invalid artist name"; return; } create.close(); root.close(); root.picked({ name: n }); }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: create.close() },
            DButton { variant: "filled"; text: "Create"; onClicked: create.ok() }
        ]
    }
}
