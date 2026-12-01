import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's zone picker (DMS ZonePicker): pick the zone you control, Transfer the current zone's
// playback to another, or Group: tick zones (all their outputs) and Save. Ungroup only when the
// current zone has more than one output. The RAAT endpoint of this device can be switched here.
// Placed above anchorItem on desktop, along the bottom of the window on a phone.
Controls.Popup {
    id: root
    property Item anchorItem: null
    property bool compact: false
    property real barsHeight: 0       // without an anchor: sit above the window's bottom bars
    property string mode: "select"     // select | transfer | group
    property var picked: []
    function openIn(m, anchor) {
        if (anchor !== undefined)
            anchorItem = anchor;
        mode = m || "select";
        picked = mode === "group" ? (Roon.currentZone.outputs || []).map(o => o.id) : [];
        open();
    }
    onClosed: mode = "select"

    readonly property Item overlay: Controls.Overlay.overlay
    width: compact && overlay ? overlay.width : Kirigami.Units.gridUnit * 22
    x: {
        if (!overlay) return 0;
        if (compact) return 0;   // a bottom sheet on a phone
        if (!anchorItem) return (overlay.width - width) / 2;
        const p = anchorItem.mapToItem(overlay, anchorItem.width, 0);
        return Math.max(Kirigami.Units.smallSpacing, Math.min(overlay.width - width - Kirigami.Units.smallSpacing, p.x - width));
    }
    y: {
        if (!overlay) return 0;
        if (compact) return overlay.height - height;
        const p = anchorItem ? anchorItem.mapToItem(overlay, 0, 0) : Qt.point(0, overlay.height - barsHeight);
        return Math.max(Kirigami.Units.smallSpacing, p.y - height - Kirigami.Units.smallSpacing);
    }
    padding: Kirigami.Units.smallSpacing
    modal: compact
    focus: true

    contentItem: ColumnLayout {
        spacing: 0
        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            level: 4
            text: root.mode === "transfer" ? "Transfer to…" : root.mode === "group" ? "Group zones" : "Zones"
        }
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(zoneCol.implicitHeight, (root.overlay ? root.overlay.height * 0.55 : 400))
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            contentWidth: availableWidth
            ColumnLayout {
                id: zoneCol
                width: parent.width
                spacing: 0
                Repeater {
                    model: Roon.zones
                    delegate: Controls.ItemDelegate {
                        id: zoneRow
                        required property var modelData
                        readonly property bool current: modelData.id === Roon.currentZoneId
                        readonly property var outputIds: (modelData.outputs || []).map(o => o.id)
                        readonly property bool ticked: outputIds.length > 0 && outputIds.every(id => root.picked.indexOf(id) >= 0)
                        visible: !(root.mode === "transfer" && current)
                        rightPadding: root.mode === "select" ? Kirigami.Units.gridUnit * 3 : leftPadding
                        Layout.fillWidth: true
                        highlighted: current && root.mode === "select"
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Controls.CheckBox {
                                visible: root.mode === "group"
                                checked: zoneRow.ticked
                                onToggled: zoneRow.clicked()
                            }
                            Kirigami.Icon {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                source: zoneRow.modelData.device === "computer" ? "computer" : "audio-speakers"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                RowLayout {
                                    Layout.fillWidth: true
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: zoneRow.modelData.name || ""
                                        elide: Text.ElideRight
                                        font.weight: zoneRow.current ? Font.DemiBold : Font.Normal
                                        color: zoneRow.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                    }
                                    NowPlayingBars {
                                        visible: zoneRow.modelData.state === "playing" && root.mode !== "select"
                                        color: zoneRow.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.highlightColor
                                    }
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    readonly property var np: zoneRow.modelData.nowPlaying || ({})
                                    text: np.title ? np.title + (np.artist ? " · " + np.artist : "") : Ui.zoneStateText(zoneRow.modelData.state)
                                    elide: Text.ElideRight
                                    font: Ui.smallFont
                                    color: zoneRow.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                                }
                            }
                        }
                        // Per-zone play / pause: the transport command names the zone, so it acts on this row, not the selected zone.
                        Controls.ToolButton {
                            id: zonePlay
                            visible: root.mode === "select"
                            anchors.right: parent.right
                            anchors.rightMargin: Kirigami.Units.smallSpacing
                            anchors.verticalCenter: parent.verticalCenter
                            readonly property bool playing: zoneRow.modelData.state === "playing"
                            enabled: playing || zoneRow.modelData.state === "paused" || !!(zoneRow.modelData.nowPlaying || ({})).title
                            icon.name: playing ? "media-playback-pause" : "media-playback-start"
                            text: playing ? "Pause" : "Play"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: text + " " + (zoneRow.modelData.name || "")
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: Roon.muse("playpause", { zone: zoneRow.modelData.id })
                        }
                        onClicked: {
                            if (root.mode === "transfer") {
                                Roon.transferZone(modelData.id);
                                root.close();
                            } else if (root.mode === "group") {
                                const ids = root.picked.filter(id => outputIds.indexOf(id) < 0);
                                root.picked = ticked ? ids : ids.concat(outputIds);
                            } else {
                                Roon.currentZoneId = modelData.id;
                                root.close();
                            }
                        }
                    }
                }
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: root.mode === "select" && !!Roon.raatEndpoint.compiled
        }
        Controls.SwitchDelegate {
            Layout.fillWidth: true
            visible: root.mode === "select" && !!Roon.raatEndpoint.compiled
            icon.name: "audio-headphones"
            text: "This device (RAAT)"
            checked: !!Roon.raatEndpoint.enabled
            onToggled: Roon.setRaatEndpointConfig({ enabled: checked })
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    source: "audio-headphones"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: "This device (RAAT)"; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: Roon.raatEndpoint.running ? "Active · " + (Roon.raatEndpoint.backend || "pipewire") : "Off"
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                }
                Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5 }   // the switch indicator
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.Button {
                visible: root.mode === "select"
                icon.name: "media-playback-pause"
                text: "Pause all"
                onClicked: { Roon.muse("pauseAllZones"); root.close(); }
            }
            Item { Layout.fillWidth: true }
            Controls.Button {
                visible: root.mode === "select" && (Roon.currentZone.outputs || []).length > 1
                icon.name: "object-ungroup"
                text: "Ungroup"
                onClicked: { Roon.ungroupCurrent(); root.close(); }
            }
            Controls.Button {
                visible: root.mode === "select" && (Roon.zones || []).length > 1
                icon.name: "object-group"
                text: "Group zones"
                onClicked: root.openIn("group")
            }
            Controls.Button {
                visible: root.mode !== "select"
                text: "Cancel"
                onClicked: root.close()
            }
            Controls.Button {
                visible: root.mode === "group"
                highlighted: true
                icon.name: "dialog-ok"
                text: "Save"
                enabled: root.picked.length > 1
                onClicked: { Roon.groupOutputs(root.picked); root.close(); }
            }
        }
    }
}
