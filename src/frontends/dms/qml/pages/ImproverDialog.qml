import QtQuick
import Loom

// Roon's playlist improver overlay: the improvements of one kind ("Missing track found", "Upgrade quality",
// "Duplicate track will be removed", "Matched to library"), each ticked by default, "Select all" /
// "Select none", and "Save 1 improvement" / "Save N improvements" (commitImprovements {oid, items}).
// Data: playlistImproverItems {oid} -> prop playlistImproverItems.
DDialog {
    id: root
    property string oid: ""
    property string label: ""
    readonly property var data: Roon.playlistImproverItems || ({})
    readonly property var items: Array.prototype.slice.call(data.items || []).filter(i => label === "" || i.label === label)
    property var off: ({})
    readonly property var chosen: items.filter(i => !off[i.id]).map(i => i.id)
    heading: "Improve"
    dialogWidth: 520
    function begin(playlistOid, lbl) { oid = playlistOid; label = lbl || ""; off = ({}); Roon.muse("playlistImproverItems", { oid: playlistOid }); open(); }
    Row {
        spacing: Ui.spacingS
        DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Select all"; onClicked: root.off = ({}) }
        DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Select none"; onClicked: { const o = {}; for (const i of root.items) o[i.id] = true; root.off = o; } }
    }
    StyledText { visible: !!root.data.loading; text: "Loading…"; color: Theme.onSurfaceVariant }
    Repeater {
        model: root.items
        delegate: ListRow {
            required property var modelData
            width: parent.width
            height: 64
            onClicked: { const o = Object.assign({}, root.off); if (o[modelData.id]) delete o[modelData.id]; else o[modelData.id] = true; root.off = o; }
            Row {
                anchors.fill: parent
                spacing: Ui.spacingM
                DIcon { name: root.off[modelData.id] ? "check_box_outline_blank" : "check_box"; filled: !root.off[modelData.id]; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { text: (modelData.new && modelData.new.title) || (modelData.old && modelData.old.title) || ""; font.weight: Ui.fontWeightMedium }
                    StyledText { text: modelData.label || ""; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall }
                }
            }
        }
    }
    buttons: [
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton {
            variant: "filled"
            enabled: root.chosen.length > 0
            text: root.chosen.length === 1 ? "Save 1 improvement" : "Save " + root.chosen.length + " improvements"
            onClicked: { Roon.muse("commitImprovements", { oid: root.oid, items: root.chosen }); root.close(); }
        }
    ]
}
