import QtQuick
import Loom

// Roon's "Zone info" (win_endpoint_description): a grouped zone's name field (placeholder: the
// name made from its endpoints; Enter renames, empty goes back to it), then under "Zones" each
// endpoint (dimmed when not available): its type text, device line and address, and its own
// "Zone name" field (placeholder "Unnamed": outputRename).
DDialog {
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
    component NameField: Rectangle {
        id: nf
        property string placeholder
        property string initial
        signal submitted(string text)
        width: parent ? parent.width : 0
        height: 44
        radius: Theme.radius("xs")
        color: Theme.surfaceContainerHighest
        border.width: input.activeFocus ? 2 : 0
        border.color: Theme.primary
        Component.onCompleted: input.text = initial
        onInitialChanged: if (!input.activeFocus) input.text = initial
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: Ui.spacingM
            anchors.rightMargin: Ui.spacingM
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeLarge
            color: Theme.onSurface
            onAccepted: { nf.submitted(text.trim()); focus = false; }
            StyledText { visible: input.text === ""; anchors.verticalCenter: parent.verticalCenter; text: nf.placeholder; color: Theme.onSurfaceVariant }
        }
    }

    Column {
        visible: root.outs.length > 1
        width: parent.width
        spacing: Ui.spacingXS
        StyledText { text: "Grouped zone name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        NameField {
            placeholder: root.defaultName()
            initial: root.zone.name !== root.defaultName() ? (root.zone.name || "") : ""
            onSubmitted: t => Roon.renameAudioZone(root.zone.zoneOid || "", t)
        }
    }
    StyledText { text: "Zones"; color: Theme.primary; font.weight: Ui.fontWeightMedium }
    Repeater {
        model: root.outs
        delegate: Rectangle {
            id: epCard
            required property var modelData
            width: parent.width
            height: epCol.implicitHeight + Ui.spacingL * 2
            radius: Theme.radius("l")
            color: Theme.surfaceContainerHighest
            opacity: modelData.available === false ? 0.5 : 1
            Column {
                id: epCol
                anchors.fill: parent
                anchors.margins: Ui.spacingL
                spacing: Ui.spacingXS
                StyledText { width: parent.width; text: epCard.modelData.typeText || "Networked Audio device"; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; visible: text !== ""; text: epCard.modelData.device || ""; color: Theme.onSurfaceVariant }
                StyledText { width: parent.width; visible: text !== ""; text: epCard.modelData.deviceInfo || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                StyledText { text: "Zone name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; topPadding: Ui.spacingXS }
                NameField {
                    placeholder: "Unnamed"
                    initial: epCard.modelData.endpointName !== undefined ? epCard.modelData.endpointName : (epCard.modelData.name || "")
                    onSubmitted: t => Roon.muse("outputRename", { output: epCard.modelData.id, name: t })
                }
            }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
