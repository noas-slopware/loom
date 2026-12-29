import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's "Zone grouping" (dialog_group_zones): the selected zone's own endpoints under "Currently in
// zone" (its first endpoint stays and is not listed), the link candidates of that first endpoint
// under "Add to zone" (one row per candidate zone, with its now playing and a play / pause), the
// zones that can't join ("<n> zones can't be grouped here." and "Why?"), then Save: `group {zone,
// outputs}` with the first endpoint plus every ticked one. zoneOp drives "Linking...".
LoomDialog {
    id: root
    heading: "Zone grouping"
    dialogWidth: 440
    property string zoneId: ""
    readonly property var zone: (Roon.zones || []).find(z => z.id === zoneId) || ({})
    readonly property var outs: zone.outputs || []
    readonly property var first: outs.length ? outs[0] : ({})
    readonly property var current: outs.slice(1)
    // Candidate zones: the zones owning first.linkCandidates, minus this zone.
    readonly property var candidateZones: {
        const ids = [];
        for (const c of (first.linkCandidates || []))
            if (c.zone !== zoneId && ids.indexOf(c.zone) < 0) ids.push(c.zone);
        return (Roon.zones || []).filter(z => ids.indexOf(z.id) >= 0);
    }
    readonly property var candidateOutputs: (first.linkCandidates || []).map(c => c.output)
    readonly property var incompatible: (Roon.zones || []).filter(z => z.id !== zoneId && !candidateZones.some(c => c.id === z.id))
    property var picked: []
    property bool saving: false
    readonly property var op: Roon.zoneOp || ({})
    readonly property bool linking: saving && op.op === "link" && op.state === "busy"

    function begin(id) {
        zoneId = id;
        picked = current.map(o => o.id);
        saving = false;
        open();
    }
    function toggle(ids) {
        const on = ids.every(i => picked.indexOf(i) >= 0);
        const rest = picked.filter(i => ids.indexOf(i) < 0);
        picked = on ? rest : rest.concat(ids);
    }
    // Screenshot hooks.
    function showWhy() { whyDlg.get().open(); }
    function showInfo() { zoneInfo.get().begin(incompatible.length ? incompatible[0].id : zoneId); }
    function save() {
        saving = true;
        Roon.muse("group", { zone: zoneId, outputs: [first.id].concat(picked) });
    }
    // Roon closes the dialog by itself when the zone list empties or the zone goes away, and after Save.
    Connections {
        target: Roon
        function onZonesChanged() { if (root.visible && (!(Roon.zones || []).length || !root.zone.id) && !root.saving) root.close(); }
        function onZoneOpChanged() {
            if (!root.saving) return;
            if (root.op.op === "link" && root.op.state === "done") root.close();
            if (root.op.op === "link" && root.op.state === "failed") root.saving = false;
        }
    }

    component Tick: DIcon {
        size: Style.iconSize
        property bool on: false
        name: on ? "check_box" : "check_box_outline_blank"
        filled: on
        color: on ? Style.primary : Style.onSurfaceVariant
    }

    LineText { visible: root.current.length > 0; text: "Currently in zone"; color: Style.primary; font.weight: Style.fontWeightMedium }
    Repeater {
        model: root.current
        delegate: Rectangle {
            id: cur
            required property var modelData
            readonly property bool on: root.picked.indexOf(modelData.id) >= 0
            width: parent.width
            height: Math.max(52, curLines.implicitHeight + Style.spacingM * 2)
            radius: Style.cornerRadiusM
            color: on ? Style.secondaryContainer : Style.chipSurfaceNested
            StateLayer { id: cm; anchors.fill: parent; onClicked: root.toggle([cur.modelData.id]) }
            Row {
                anchors.fill: parent
                anchors.leftMargin: Style.spacingM
                anchors.rightMargin: Style.spacingM
                spacing: Style.spacingM
                Tick { on: cur.on; anchors.verticalCenter: parent.verticalCenter }
                EndpointLines { id: curLines; width: parent.width - 40; output: cur.modelData; renamable: true; anchors.verticalCenter: parent.verticalCenter }
            }
        }
    }

    LineText { visible: root.candidateZones.length > 0; text: "Add to zone"; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
    Repeater {
        model: root.candidateZones
        delegate: Rectangle {
            id: cand
            required property var modelData
            readonly property var ids: (modelData.outputs || []).map(o => o.id).filter(i => root.candidateOutputs.indexOf(i) >= 0)
            readonly property bool on: ids.length > 0 && ids.every(i => root.picked.indexOf(i) >= 0)
            readonly property var np: modelData.nowPlaying || ({})
            width: parent.width
            height: candCol.implicitHeight + Style.spacingM * 2
            radius: Style.cornerRadiusM
            color: on ? Style.secondaryContainer : Style.chipSurfaceNested
            StateLayer { id: am; anchors.fill: parent; onClicked: root.toggle(cand.ids) }
            Row {
                anchors.fill: parent
                anchors.margins: Style.spacingM
                spacing: Style.spacingM
                Tick { on: cand.on; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    id: candCol
                    width: parent.width - 40 - candPlay.width - Style.spacingM * 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    LineText { width: parent.width; text: cand.np.title || "Nothing playing"; font.weight: Style.fontWeightMedium }
                    LineText { width: parent.width; visible: text !== ""; text: cand.np.title ? cand.np.artist || "" : ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    Repeater {
                        model: cand.modelData.outputs || []
                        delegate: EndpointLines { required property var modelData; width: candCol.width; output: modelData }
                    }
                }
                LoomIconButton {
                    id: candPlay
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: cand.modelData.state === "playing" ? "pause" : "play_arrow"
                    iconFilled: true
                    tooltipText: cand.modelData.state === "playing" ? "Pause" : "Play"
                    onClicked: Roon.muse("playpause", { zone: cand.modelData.id })
                }
            }
        }
    }

    Row {
        visible: root.incompatible.length > 0
        spacing: Style.spacingS
        topPadding: Style.spacingS
        LineText {
            text: root.incompatible.length === 1 ? "1 zone can't be grouped here." : root.incompatible.length + " zones can't be grouped here."
            color: Style.onSurfaceVariant
            anchors.verticalCenter: parent.verticalCenter
        }
        LinkText {
            text: "Why?"
            color: Style.primary
            anchors.verticalCenter: parent.verticalCenter
            onActivated: whyDlg.get().open()
        }
    }
    LineText {
        visible: !!root.op.error && root.op.op === "link" && root.op.state === "failed"
        width: parent.width
        text: root.op.error || ""
        color: Style.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    // "Why?" (win_group_endpoint_unavailable).
    Lazy {
        id: whyDlg
        LoomDialog {
            id: whyDlg
            dialogWidth: 420
            LineText { width: parent.width; text: "The following can't be grouped with the currently selected zone:"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            Repeater {
                model: root.incompatible
                delegate: Row {
                    required property var modelData
                    width: parent.width
                    spacing: Style.spacingS
                    LineText { width: parent.width - 40 - Style.spacingS; text: modelData.name || "Unnamed"; anchors.verticalCenter: parent.verticalCenter }
                    LoomIconButton { iconName: "info"; tooltipText: "Zone info"; anchors.verticalCenter: parent.verticalCenter; onClicked: zoneInfo.get().begin(modelData.id) }
                }
            }
            LineText { width: parent.width; text: "It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)"; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LineText {
                width: parent.width
                textFormat: Text.StyledText
                text: "Zones that use RAAT (like Roon Bridge or Roon Ready devices) can be linked with each other, unless they're configured as Private zones."
                linkColor: Style.primary
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                onLinkActivated: link => Ui.openWeb(link)
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton; cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: whyDlg.close() } ]
        }
    }
    Lazy { id: zoneInfo; ZoneInfoDialog {} }

    buttons: [
        DLoadingIndicator { visible: root.linking; running: visible; size: 32; },
        LineText { visible: root.linking; text: "Linking..."; color: Style.onSurfaceVariant; anchors.verticalCenter: parent ? parent.verticalCenter : undefined },
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: "Save"; enabled: !root.linking && !!root.first.id; onClicked: root.save() }
    ]
}
