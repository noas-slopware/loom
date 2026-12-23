import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ZoneIcons.js" as ZoneIcons

// Roon's zone picker (popup_zone_picker): one row per zone with its icon, name (bold while selected), the now playing
// title and a line per endpoint (EndpointLines); a tap selects the zone, the right button plays / pauses that zone.
// Footer: "Pause all" and, when the selected zone can be linked to another, "Group" (Zone grouping). With no zones Roon
// sends you to Settings > Audio. The RAAT endpoint of this device can be switched here too (Loom's own output).
// Placed above anchorItem on desktop, along the bottom of the window on a phone.
Controls.Popup {
    id: root
    property Item anchorItem: null
    property bool compact: false
    property real barsHeight: 0       // without an anchor: sit above the window's bottom bars
    property var dialogs: null           // ZoneControlDialogs: openGroup()
    function openIn(m, anchor) {
        if (anchor !== undefined)
            anchorItem = anchor;
        open();
    }

    readonly property var zones: Roon.zones || []
    readonly property var current: zones.find(z => z.id === Roon.currentZoneId) || ({})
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
            text: "Zones"
        }
        // No zones: Roon's sentence, the "Audio Setup" part goes to Settings > Audio.
        Controls.Label {
            visible: root.zones.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            text: "You don't have any zones! Go to <a href=\"audio\">Audio Setup</a> and configure your Audio devices."
            onLinkActivated: { root.close(); if (Router.window) Router.window.go("settings", { section: "audio" }); }
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        Controls.ScrollView {
            visible: root.zones.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(zoneCol.implicitHeight, (root.overlay ? root.overlay.height * 0.55 : 400))
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            contentWidth: availableWidth
            ColumnLayout {
                id: zoneCol
                width: parent.width
                spacing: 0
                Repeater {
                    model: root.zones
                    delegate: Controls.ItemDelegate {
                        id: zoneRow
                        required property var modelData
                        readonly property bool current: modelData.id === Roon.currentZoneId
                        rightPadding: Kirigami.Units.gridUnit * 3
                        Layout.fillWidth: true
                        highlighted: current
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Kirigami.Icon {
                                Layout.alignment: Qt.AlignTop
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                source: ZoneIcons.iconFor(zoneRow.modelData.iconKey)
                                color: zoneRow.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: zoneRow.modelData.name || ""
                                    elide: Text.ElideRight
                                    font.weight: zoneRow.current ? Font.Bold : Font.Normal
                                    color: zoneRow.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    readonly property var np: zoneRow.modelData.nowPlaying || ({})
                                    readonly property var ch: zoneRow.modelData.channel || null
                                    visible: text !== ""
                                    text: zoneRow.modelData.mode === "Channel" && ch ? (ch.name || "") : (np.title ? np.title + (np.artist ? " · " + np.artist : "") : "")
                                    elide: Text.ElideRight
                                    font: Ui.smallFont
                                    color: zoneRow.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                                }
                                EndpointLines {
                                    Layout.fillWidth: true
                                    Layout.topMargin: Kirigami.Units.smallSpacing / 2
                                    outputs: zoneRow.modelData.outputs || []
                                    onHighlight: zoneRow.highlighted
                                }
                            }
                        }
                        // Per-zone play / pause: the transport command names the zone, so it acts on this row, not the selected zone.
                        Controls.ToolButton {
                            id: zonePlay
                            anchors.right: parent.right
                            anchors.rightMargin: Kirigami.Units.smallSpacing
                            anchors.verticalCenter: parent.verticalCenter
                            readonly property bool playing: zoneRow.modelData.state === "playing"
                            enabled: playing || zoneRow.modelData.state === "paused" || !!(zoneRow.modelData.nowPlaying || ({})).title
                            icon.name: playing ? "media-playback-pause" : "media-playback-start"
                            text: playing ? "Pause" : "Play"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text + " " + (zoneRow.modelData.name || "")
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: Roon.muse("playpause", { zone: zoneRow.modelData.id })
                        }
                        onClicked: { Roon.currentZoneId = modelData.id; root.close(); }
                    }
                }
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: !!Roon.raatEndpoint.compiled
        }
        Controls.SwitchDelegate {
            Layout.fillWidth: true
            visible: !!Roon.raatEndpoint.compiled
            icon.name: "audio-headphones-symbolic"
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
                visible: root.zones.length > 0
                icon.name: "media-playback-pause"
                text: "Pause all"
                onClicked: { Roon.muse("pauseAllZones"); root.close(); }
            }
            Item { Layout.fillWidth: true }
            Controls.Button {
                visible: (Roon.currentZone.outputs || []).length > 1
                icon.name: "object-ungroup"
                text: "Ungroup"
                onClicked: { Roon.ungroupCurrent(); root.close(); }
            }
            // Roon: shown when the zone's first endpoint has a link candidate.
            Controls.Button {
                visible: !!root.current.canGroup
                icon.name: "object-group"
                text: "Group"
                onClicked: { root.close(); if (root.dialogs) root.dialogs.openGroup(); }
            }
        }
    }
}
