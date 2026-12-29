import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's "Transfer zone" (dialog_transfer_zone): the source zone (icon, name, its endpoints), then
// "Transfer to" and every other zone with its now playing and a play / pause. A tap transfers
// (`transfer {zone, to}`); zoneOp shows "Transferring...", closes on success (the selected zone
// follows in loomd) and shows the status when it fails.
LoomDialog {
    id: root
    heading: "Transfer zone"
    dialogWidth: 440
    property string zoneId: ""
    readonly property var zone: (Roon.zones || []).find(z => z.id === zoneId) || ({})
    readonly property var others: (Roon.zones || []).filter(z => z.id !== zoneId)
    property bool busy: false
    readonly property var op: Roon.zoneOp || ({})
    readonly property bool transferring: busy && op.op === "transfer" && op.state === "busy"
    readonly property bool failed: busy && op.op === "transfer" && op.state === "failed"
    ZoneIconMap { id: icons }
    function begin(id) { zoneId = id; busy = false; open(); }
    Connections {
        target: Roon
        function onZoneOpChanged() { if (root.busy && root.op.op === "transfer" && root.op.state === "done") root.close(); }
    }

    Row {
        width: parent.width
        spacing: Style.spacingM
        Rectangle {
            width: 44; height: 44; radius: 22
            color: Style.secondaryContainer
            DIcon { size: Style.iconSize; anchors.centerIn: parent; name: icons.symbol(root.zone.iconKey || "default"); color: Style.onSecondaryContainer }
        }
        Column {
            width: parent.width - 44 - Style.spacingM
            anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: root.zone.name || ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            Repeater {
                model: root.zone.outputs || []
                delegate: EndpointLines { required property var modelData; width: parent.width; output: modelData }
            }
        }
    }
    LineText { text: "Transfer to"; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
    Repeater {
        model: root.others
        delegate: Rectangle {
            id: tz
            required property var modelData
            readonly property var np: modelData.nowPlaying || ({})
            width: parent.width
            height: Math.max(56, tzCol.implicitHeight + Style.spacingM * 2)
            radius: Style.cornerRadiusM
            color: Style.chipSurfaceNested
            enabled: !root.transferring
            StateLayer {
                id: tm
                anchors.fill: parent
                onClicked: { root.busy = true; Roon.muse("transfer", { zone: root.zoneId, to: tz.modelData.id }); }
            }
            Row {
                anchors.fill: parent
                anchors.margins: Style.spacingM
                spacing: Style.spacingM
                DIcon { size: Style.iconSize; name: icons.symbol(tz.modelData.iconKey || "default"); color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    id: tzCol
                    width: parent.width - 24 - tzPlay.width - Style.spacingM * 2
                    anchors.verticalCenter: parent.verticalCenter
                    LineText { width: parent.width; text: tz.modelData.name; font.weight: Style.fontWeightMedium }
                    LineText { width: parent.width; text: tz.np.title || "Nothing playing"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    LineText { width: parent.width; visible: text !== ""; text: tz.np.title ? tz.np.artist || "" : ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                }
                LoomIconButton {
                    id: tzPlay
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: tz.modelData.state === "playing" ? "pause" : "play_arrow"
                    iconFilled: true
                    tooltipText: tz.modelData.state === "playing" ? "Pause" : "Play"
                    onClicked: Roon.muse("playpause", { zone: tz.modelData.id })
                }
            }
        }
    }
    LineText {
        visible: root.failed
        width: parent.width
        text: "Error: " + (root.op.error || "the zone could not be transferred.")
        color: Style.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    buttons: [
        DLoadingIndicator { visible: root.transferring; running: visible; size: 32; },
        LineText { visible: root.transferring; text: "Transferring..."; color: Style.onSurfaceVariant },
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
    ]
}
