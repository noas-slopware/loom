import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's "Transfer zone" (dialog_transfer_zone): the source zone (icon, name, its endpoints), then
// "Transfer to" and every other zone with its now playing and a play / pause. A tap transfers
// (`transfer {zone, to}`); zoneOp shows "Transferring...", closes on success (the selected zone
// follows in loomd) and shows the status when it fails.
DDialog {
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
        spacing: Ui.spacingM
        Rectangle {
            width: 44; height: 44; radius: 22
            color: Theme.secondaryContainer
            DIcon { anchors.centerIn: parent; name: icons.symbol(root.zone.iconKey || "default"); color: Theme.onSecondaryContainer }
        }
        Column {
            width: parent.width - 44 - Ui.spacingM
            anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: root.zone.name || ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
            Repeater {
                model: root.zone.outputs || []
                delegate: EndpointLines { required property var modelData; width: parent.width; output: modelData }
            }
        }
    }
    StyledText { text: "Transfer to"; color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
    Repeater {
        model: root.others
        delegate: Rectangle {
            id: tz
            required property var modelData
            readonly property var np: modelData.nowPlaying || ({})
            width: parent.width
            height: Math.max(56, tzCol.implicitHeight + Ui.spacingM * 2)
            radius: Theme.radius("m")
            color: Theme.surfaceContainerHighest
            enabled: !root.transferring
            StateLayer { hovered: tm.containsMouse; pressed: tm.pressed }
            MouseArea {
                id: tm
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: { root.busy = true; Roon.muse("transfer", { zone: root.zoneId, to: tz.modelData.id }); }
            }
            Row {
                anchors.fill: parent
                anchors.margins: Ui.spacingM
                spacing: Ui.spacingM
                DIcon { name: icons.symbol(tz.modelData.iconKey || "default"); color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    id: tzCol
                    width: parent.width - 24 - tzPlay.width - Ui.spacingM * 2
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: tz.modelData.name; font.weight: Ui.fontWeightMedium }
                    StyledText { width: parent.width; text: tz.np.title || "Nothing playing"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    StyledText { width: parent.width; visible: text !== ""; text: tz.np.title ? tz.np.artist || "" : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
                DIconButton {
                    id: tzPlay
                    anchors.verticalCenter: parent.verticalCenter
                    icon: tz.modelData.state === "playing" ? "pause" : "play_arrow"
                    iconFilled: true
                    tooltip: tz.modelData.state === "playing" ? "Pause" : "Play"
                    onClicked: Roon.muse("playpause", { zone: tz.modelData.id })
                }
            }
        }
    }
    StyledText {
        visible: root.failed
        width: parent.width
        text: "Error: " + (root.op.error || "the zone could not be transferred.")
        color: Theme.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    buttons: [
        BusyIndicator { visible: root.transferring; running: visible; width: 32; height: 32 },
        StyledText { visible: root.transferring; text: "Transferring..."; color: Theme.onSurfaceVariant },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
    ]
}
