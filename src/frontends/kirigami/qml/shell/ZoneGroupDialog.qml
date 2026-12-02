import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ZoneIcons.js" as ZoneIcons

// Roon's "Zone grouping" dialog (dialog_group_zones): "Currently in zone" (the zone's own endpoints after the first,
// which always stays), "Add to zone" (the zones whose endpoints are link candidates of the zone's first endpoint, with
// their now playing and a play / pause button), "<n> zones can't be grouped here." with "Why?", "Ungroup" by the title,
// and Save: `group {outputs}` with "Linking..." while zoneOp is busy. It closes when the zone goes away.
SheetDialog {
    id: root
    property var dialogs: null
    readonly property var zones: Roon.zones || []
    property string zoneId
    readonly property var zone: zones.find(z => z.id === zoneId) || null
    readonly property var orig: zone ? (zone.outputs || []) : []
    readonly property var first: orig[0] || ({})
    readonly property var candidates: first.linkCandidates || []
    readonly property var origIds: orig.map(o => o.id)
    // Candidate zones: other zones that have at least one link candidate output.
    readonly property var addZones: zones.filter(z => z.id !== zoneId && (z.outputs || []).some(o => candidates.some(c => c.output === o.id)))
    readonly property var badZones: zones.filter(z => z.id !== zoneId && addZones.indexOf(z) < 0)
    property var picked: []
    readonly property var op: Roon.zoneOp || ({})
    property bool waiting: false

    function openFor(id) {
        zoneId = id || Roon.currentZoneId;
        picked = orig.map(o => o.id);
        waiting = false;
        open();
    }
    function toggle(ids) {
        const on = ids.every(i => picked.indexOf(i) >= 0);
        picked = on ? picked.filter(i => ids.indexOf(i) < 0) : picked.concat(ids.filter(i => picked.indexOf(i) < 0));
    }
    function candidateIds(z) { return (z.outputs || []).filter(o => candidates.some(c => c.output === o.id)).map(o => o.id); }
    function save() {
        const out = [first.id].concat(picked.filter(i => i !== first.id));
        waiting = true;
        Roon.groupOutputs(out);
    }
    onZoneChanged: if (opened && !zone && !waiting) close()
    Connections {
        target: Roon
        function onZoneOpChanged() {
            if (!root.waiting) return;
            if (root.op.state === "done") { root.waiting = false; root.close(); }
            else if (root.op.state === "failed") root.waiting = false;
        }
    }

    title: "Zone grouping"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            visible: root.orig.length > 1
            text: "Ungroup"
            icon.name: "object-ungroup"
            enabled: !root.waiting
            onTriggered: { root.waiting = true; Roon.muse("ungroup", { zone: root.zoneId }); }
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Save"
            icon.name: "dialog-ok"
            enabled: !root.waiting && !!root.zone
            onTriggered: root.save()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            visible: root.waiting || root.op.state === "failed"
            Layout.fillWidth: true
            Controls.BusyIndicator { visible: root.waiting; running: visible; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: root.waiting ? (root.op.text || "Linking...") : (root.op.error || "")
                color: root.waiting ? Kirigami.Theme.textColor : Kirigami.Theme.negativeTextColor
            }
        }

        // The zone itself.
        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon { source: ZoneIcons.iconFor(root.zone ? root.zone.iconKey : ""); Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { Layout.fillWidth: true; text: root.zone ? root.zone.name : ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                EndpointLines { Layout.fillWidth: true; outputs: root.orig.slice(0, 1) }
            }
        }

        Kirigami.Heading { visible: root.orig.length > 1; level: 5; text: "Currently in zone" }
        Repeater {
            model: root.orig.slice(1)
            delegate: Controls.CheckDelegate {
                id: er
                required property var modelData
                Layout.fillWidth: true
                checkable: false
                checked: root.picked.indexOf(modelData.id) >= 0
                onClicked: root.toggle([modelData.id])
                contentItem: EndpointLines { outputs: [er.modelData] }
            }
        }

        Kirigami.Heading { visible: root.addZones.length > 0; level: 5; text: "Add to zone" }
        Repeater {
            model: root.addZones
            delegate: Controls.CheckDelegate {
                id: zr
                required property var modelData
                readonly property var ids: root.candidateIds(modelData)
                readonly property var np: modelData.nowPlaying || ({})
                Layout.fillWidth: true
                checkable: false
                checked: ids.length > 0 && ids.every(i => root.picked.indexOf(i) >= 0)
                onClicked: root.toggle(ids)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: zr.modelData.name || ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: zr.np.title ? zr.np.title : "Nothing playing"
                            elide: Text.ElideRight
                            font: Ui.smallFont
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!zr.np.title && !!zr.np.artist
                            text: zr.np.artist || ""
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                        EndpointLines { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.smallSpacing / 2; outputs: zr.modelData.outputs || [] }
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
                    Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 1.5 }   // the check indicator
                }
            }
        }

        RowLayout {
            visible: root.badZones.length > 0
            Layout.fillWidth: true
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: root.badZones.length === 1 ? "1 zone can't be grouped here." : root.badZones.length + " zones can't be grouped here."
            }
            Controls.Button { flat: true; text: "Why?"; icon.name: "help-about"; onClicked: why.open() }
        }
    }

    // win_group_endpoint_unavailable
    SheetDialog {
        id: why
        parent: root.parent
        title: "Zone grouping"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: Kirigami.Units.gridUnit * 20; wrapMode: Text.Wrap; text: "The following can't be grouped with the currently selected zone:" }
            Repeater {
                model: root.badZones
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Controls.Label { Layout.fillWidth: true; text: parent.modelData.name || "Unnamed"; elide: Text.ElideRight; font.weight: Font.DemiBold }
                    Controls.ToolButton {
                        icon.name: "documentinfo"
                        text: "Zone info"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: if (root.dialogs) root.dialogs.openZoneInfo(parent.modelData.id)
                    }
                }
            }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: Kirigami.Units.gridUnit * 20; wrapMode: Text.Wrap; text: "It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)" }
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 20
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: "Zones that use <a href=\"http://go.roonlabs.com/Roon/kbraat\">RAAT</a> (like Roon Bridge or Roon Ready devices) can be linked with each other, unless they're configured as <a href=\"http://go.roonlabs.com/Roon/kbprivatezones\">Private zones</a>."
                onLinkActivated: link => Qt.openUrlExternally(link)
                HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
        }
    }
    function shotWhy() { why.open(); }
}
