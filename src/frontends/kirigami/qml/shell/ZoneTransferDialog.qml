import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ZoneIcons.js" as ZoneIcons

// Roon's "Transfer zone" dialog (dialog_transfer_zone): the source zone (icon, name, its endpoints), "Transfer to" and
// every other zone with its now playing ("Nothing playing") and a play / pause button. A tap is `transfer {to}`:
// "Transferring..." while zoneOp is busy, then it closes (the selected zone follows) or shows the error.
SheetDialog {
    id: root
    readonly property var zones: Roon.zones || []
    property string zoneId
    readonly property var zone: zones.find(z => z.id === zoneId) || null
    readonly property var op: Roon.zoneOp || ({})
    property bool waiting: false

    function openFor(id) { zoneId = id || Roon.currentZoneId; waiting = false; open(); }
    Connections {
        target: Roon
        function onZoneOpChanged() {
            if (!root.waiting) return;
            if (root.op.state === "done") { root.waiting = false; root.close(); }
            else if (root.op.state === "failed") root.waiting = false;
        }
    }

    title: "Transfer zone"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon { Layout.alignment: Qt.AlignTop; source: ZoneIcons.iconFor(root.zone ? root.zone.iconKey : ""); Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { Layout.fillWidth: true; text: root.zone ? root.zone.name : ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                EndpointLines { Layout.fillWidth: true; outputs: root.zone ? (root.zone.outputs || []) : [] }
            }
        }
        RowLayout {
            visible: root.waiting || root.op.state === "failed"
            Layout.fillWidth: true
            Controls.BusyIndicator { visible: root.waiting; running: visible; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: root.waiting ? (root.op.text || "Transferring...") : (root.op.error || "")
                color: root.waiting ? Kirigami.Theme.textColor : Kirigami.Theme.negativeTextColor
            }
        }
        Kirigami.Heading { level: 5; text: "Transfer to" }
        Repeater {
            model: root.zones.filter(z => z.id !== root.zoneId)
            delegate: Controls.ItemDelegate {
                id: zr
                required property var modelData
                readonly property var np: modelData.nowPlaying || ({})
                Layout.fillWidth: true
                enabled: !root.waiting
                onClicked: { root.waiting = true; Roon.transferZone(modelData.id); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon { source: ZoneIcons.iconFor(zr.modelData.iconKey); Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: zr.modelData.name || ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; text: zr.np.title ? zr.np.title : "Nothing playing"; elide: Text.ElideRight; font: Ui.smallFont }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!zr.np.title && !!zr.np.artist
                            text: zr.np.artist || ""
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    Controls.ToolButton {
                        readonly property bool playing: zr.modelData.state === "playing"
                        enabled: playing || zr.modelData.state === "paused" || !!zr.np.title
                        icon.name: playing ? "media-playback-pause" : "media-playback-start"
                        text: playing ? "Pause" : "Play"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("playpause", { zone: zr.modelData.id })
                    }
                }
            }
        }
    }
}
