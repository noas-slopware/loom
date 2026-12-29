import QtQuick
import Loom
import qs.DCommon.Common

// Roon's "Zone info" (win_endpoint_description): a grouped zone's name field (placeholderText: the
// name made from its endpoints; Enter renames, empty goes back to it), then under "Zones" each
// endpoint (dimmed when not available): its type text, device line and address, and its own
// "Zone name" field (placeholder "Unnamed": outputRename).
LoomDialog {
    id: root
    heading: "Zone info"
    dialogWidth: 420
    property string zoneId: ""
    readonly property var zone: (Roon.zones || []).find(z => z.id === zoneId) || ({})
    readonly property var outs: zone.outputs || []
    function begin(id) { zoneId = id; open(); }
    // Roon's $zone_plus_count_name: the first endpoint's name + the count of the others.
    function defaultName() {
        const n = outs.length ? (outs[0].endpointName || outs[0].name || "Unnamed") : "";
        return outs.length > 1 ? n + " + " + (outs.length - 1) : n;
    }
    component NameField: LoomTextField {
        id: nf
        property string initial
        signal submitted(string text)
        width: parent ? parent.width : 0
        Component.onCompleted: text = initial
        onInitialChanged: if (!getActiveFocus()) text = initial
        onAccepted: { submitted(text.trim()); setFocus(false); }
    }

    Column {
        visible: root.outs.length > 1
        width: parent.width
        spacing: Style.spacingXS
        LineText { text: "Grouped zone name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        NameField {
            placeholderText: root.defaultName()
            initial: root.zone.name !== root.defaultName() ? (root.zone.name || "") : ""
            onSubmitted: t => Roon.renameAudioZone(root.zone.zoneOid || "", t)
        }
    }
    LineText { text: "Zones"; color: Style.primary; font.weight: Style.fontWeightMedium }
    Repeater {
        model: root.outs
        delegate: Rectangle {
            id: epCard
            required property var modelData
            width: parent.width
            height: epCol.implicitHeight + Style.spacingL * 2
            radius: Style.cornerRadiusL
            color: Style.chipSurfaceNested
            opacity: modelData.available === false ? 0.5 : 1
            Column {
                id: epCol
                anchors.fill: parent
                anchors.margins: Style.spacingL
                spacing: Style.spacingXS
                LineText { width: parent.width; text: epCard.modelData.typeText || "Networked Audio device"; font.weight: Style.fontWeightMedium }
                LineText { width: parent.width; visible: text !== ""; text: epCard.modelData.device || ""; color: Style.onSurfaceVariant }
                LineText { width: parent.width; visible: text !== ""; text: epCard.modelData.deviceInfo || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                LineText { text: "Zone name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; topPadding: Style.spacingXS }
                NameField {
                    placeholderText: "Unnamed"
                    initial: epCard.modelData.endpointName !== undefined ? epCard.modelData.endpointName : (epCard.modelData.name || "")
                    onSubmitted: t => Roon.muse("outputRename", { output: epCard.modelData.id, name: t })
                }
            }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
