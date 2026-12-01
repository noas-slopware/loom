import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's "Zone grouping" (dialog_group_zones): the selected zone's own endpoints under "Currently in
// zone" (its first endpoint stays and is not listed), the link candidates of that first endpoint
// under "Add to zone" (one row per candidate zone, with its now playing and a play / pause), the
// zones that can't join ("<n> zones can't be grouped here." and "Why?"), then Save: `group {zone,
// outputs}` with the first endpoint plus every ticked one. zoneOp drives "Linking...".
DDialog {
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
    function showWhy() { whyDlg.open(); }
    function showInfo() { zoneInfo.begin(incompatible.length ? incompatible[0].id : zoneId); }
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
        property bool on: false
        name: on ? "check_box" : "check_box_outline_blank"
        filled: on
        color: on ? Theme.primary : Theme.onSurfaceVariant
    }

    StyledText { visible: root.current.length > 0; text: "Currently in zone"; color: Theme.primary; font.weight: Ui.fontWeightMedium }
    Repeater {
        model: root.current
        delegate: Rectangle {
            id: cur
            required property var modelData
            readonly property bool on: root.picked.indexOf(modelData.id) >= 0
            width: parent.width
            height: Math.max(52, curLines.implicitHeight + Ui.spacingM * 2)
            radius: Theme.radius("m")
            color: on ? Theme.secondaryContainer : Theme.surfaceContainerHighest
            StateLayer { hovered: cm.containsMouse; pressed: cm.pressed }
            MouseArea { id: cm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.toggle([cur.modelData.id]) }
            Row {
                anchors.fill: parent
                anchors.leftMargin: Ui.spacingM
                anchors.rightMargin: Ui.spacingM
                spacing: Ui.spacingM
                Tick { on: cur.on; anchors.verticalCenter: parent.verticalCenter }
                EndpointLines { id: curLines; width: parent.width - 40; output: cur.modelData; renamable: true; anchors.verticalCenter: parent.verticalCenter }
            }
        }
    }

    StyledText { visible: root.candidateZones.length > 0; text: "Add to zone"; color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
    Repeater {
        model: root.candidateZones
        delegate: Rectangle {
            id: cand
            required property var modelData
            readonly property var ids: (modelData.outputs || []).map(o => o.id).filter(i => root.candidateOutputs.indexOf(i) >= 0)
            readonly property bool on: ids.length > 0 && ids.every(i => root.picked.indexOf(i) >= 0)
            readonly property var np: modelData.nowPlaying || ({})
            width: parent.width
            height: candCol.implicitHeight + Ui.spacingM * 2
            radius: Theme.radius("m")
            color: on ? Theme.secondaryContainer : Theme.surfaceContainerHighest
            StateLayer { hovered: am.containsMouse; pressed: am.pressed }
            MouseArea { id: am; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.toggle(cand.ids) }
            Row {
                anchors.fill: parent
                anchors.margins: Ui.spacingM
                spacing: Ui.spacingM
                Tick { on: cand.on; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    id: candCol
                    width: parent.width - 40 - candPlay.width - Ui.spacingM * 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    StyledText { width: parent.width; text: cand.np.title || "Nothing playing"; font.weight: Ui.fontWeightMedium }
                    StyledText { width: parent.width; visible: text !== ""; text: cand.np.title ? cand.np.artist || "" : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    Repeater {
                        model: cand.modelData.outputs || []
                        delegate: EndpointLines { required property var modelData; width: candCol.width; output: modelData }
                    }
                }
                DIconButton {
                    id: candPlay
                    anchors.verticalCenter: parent.verticalCenter
                    icon: cand.modelData.state === "playing" ? "pause" : "play_arrow"
                    iconFilled: true
                    tooltip: cand.modelData.state === "playing" ? "Pause" : "Play"
                    onClicked: Roon.muse("playpause", { zone: cand.modelData.id })
                }
            }
        }
    }

    Row {
        visible: root.incompatible.length > 0
        spacing: Ui.spacingS
        topPadding: Ui.spacingS
        StyledText {
            text: root.incompatible.length === 1 ? "1 zone can't be grouped here." : root.incompatible.length + " zones can't be grouped here."
            color: Theme.onSurfaceVariant
            anchors.verticalCenter: parent.verticalCenter
        }
        LinkText {
            text: "Why?"
            color: Theme.primary
            anchors.verticalCenter: parent.verticalCenter
            onActivated: whyDlg.open()
        }
    }
    StyledText {
        visible: !!root.op.error && root.op.op === "link" && root.op.state === "failed"
        width: parent.width
        text: root.op.error || ""
        color: Theme.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    // "Why?" (win_group_endpoint_unavailable).
    DDialog {
        id: whyDlg
        dialogWidth: 420
        StyledText { width: parent.width; text: "The following can't be grouped with the currently selected zone:"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Repeater {
            model: root.incompatible
            delegate: Row {
                required property var modelData
                width: parent.width
                spacing: Ui.spacingS
                StyledText { width: parent.width - 40 - Ui.spacingS; text: modelData.name || "Unnamed"; anchors.verticalCenter: parent.verticalCenter }
                DIconButton { icon: "info"; tooltip: "Zone info"; anchors.verticalCenter: parent.verticalCenter; onClicked: zoneInfo.begin(modelData.id) }
            }
        }
        StyledText { width: parent.width; text: "It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)"; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText {
            width: parent.width
            textFormat: Text.StyledText
            text: "Zones that use <a href=\"http://go.roonlabs.com/Roon/kbraat\">RAAT</a> (like Roon Bridge or Roon Ready devices) can be linked with each other, unless they're configured as <a href=\"http://go.roonlabs.com/Roon/kbprivatezones\">Private zones</a>."
            linkColor: Theme.primary
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            onLinkActivated: link => Ui.openWeb(link)
            MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton; cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: whyDlg.close() } ]
    }
    ZoneInfoDialog { id: zoneInfo }

    buttons: [
        BusyIndicator { visible: root.linking; running: visible; width: 32; height: 32 },
        StyledText { visible: root.linking; text: "Linking..."; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent ? parent.verticalCenter : undefined },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { variant: "filled"; text: "Save"; enabled: !root.linking && !!root.first.id; onClicked: root.save() }
    ]
}
