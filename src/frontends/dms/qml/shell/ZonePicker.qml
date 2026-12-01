import QtQuick
import QtQuick.Controls.Basic
import Loom

// Zone picker: pick the zone you control; Group lives here too (help: zone).
Popup {
    id: root
    focus: true

    // Compact windows (under 600 dp): a bottom sheet over a scrim instead of a popover at its button.
    readonly property bool sheet: Ui.compact && !!Overlay.overlay
    function placeSheet() {
        if (!sheet || !parent) return;
        const o = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = parent.mapFromItem(Overlay.overlay, 0, 0).x;
        y = o.y;
    }
    modal: sheet
    dim: sheet
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onAboutToShow: Qt.callLater(placeSheet)
    onHeightChanged: if (visible) placeSheet()
    // "select": control another zone; "transfer": move the current zone's playback to the
    // picked one; "group": tick outputs and Save (the current zone's ones start ticked).
    property string mode: "select"
    property var picked: []
    function openIn(m) {
        mode = m;
        picked = m === "group" ? (Roon.currentZone.outputs || []).map(o => o.id) : [];
        open();
    }
    onClosed: mode = "select"
    // Roon's zone states, as words.
    function stateText(state) {
        return ({ playing: "Playing", paused: "Paused", loading: "Loading…", stopped: "Stopped" })[state] || "Stopped";
    }
    width: sheet ? Overlay.overlay.width : 320
    padding: Ui.spacingS
    background: PopupSurface {}
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.mediumDuration }
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Ui.longDuration; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: 2
        StyledText {
            leftPadding: Ui.spacingM
            topPadding: Ui.spacingS
            bottomPadding: Ui.spacingS
            text: root.mode === "transfer" ? "Transfer to…" : root.mode === "group" ? "Group zones" : "Zones"
            font.pixelSize: Ui.fontSizeLarge
            font.weight: Ui.fontWeightMedium
        }
        Repeater {
            model: Roon.zones
            delegate: Rectangle {
                id: zoneRow
                required property var modelData
                readonly property bool current: modelData.id === Roon.currentZoneId
                readonly property var outputIds: (modelData.outputs || []).map(o => o.id)
                readonly property bool ticked: outputIds.length > 0 && outputIds.every(id => root.picked.indexOf(id) >= 0)
                visible: !(root.mode === "transfer" && current)
                width: root.availableWidth
                height: 56
                radius: Theme.radius("m")
                color: current ? Theme.secondaryContainer : "transparent"
                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingM
                    DIcon {
                        visible: root.mode === "group"
                        name: zoneRow.ticked ? "check_box" : "check_box_outline_blank"
                        filled: zoneRow.ticked
                        color: zoneRow.ticked ? Theme.primary : Theme.onSurfaceVariant
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    DIcon {
                        name: zoneRow.modelData.device === "computer" ? "computer" : "speaker"
                        filled: zoneRow.modelData.state === "playing"
                        color: zoneRow.current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText {
                            text: zoneRow.modelData.name
                            width: root.availableWidth - 90 - (playPause.visible ? playPause.width : 0)
                            font.weight: Ui.fontWeightMedium
                            color: zoneRow.current ? Theme.onSecondaryContainer : Theme.onSurface
                        }
                        StyledText {
                            text: zoneRow.modelData.nowPlaying && zoneRow.modelData.nowPlaying.title ? zoneRow.modelData.nowPlaying.title + " · " + zoneRow.modelData.nowPlaying.artist
                                                               : root.stateText(zoneRow.modelData.state)
                            width: root.availableWidth - 90 - (playPause.visible ? playPause.width : 0)
                            font.pixelSize: Ui.fontSizeSmall
                            color: zoneRow.current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                        }
                    }
                }
                StateLayer { hovered: zm.containsMouse; pressed: zm.pressed }
                MouseArea {
                    id: zm
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.mode === "transfer") {
                            Roon.transferZone(zoneRow.modelData.id);
                            root.close();
                        } else if (root.mode === "group") {
                            const ids = root.picked.filter(id => zoneRow.outputIds.indexOf(id) < 0);
                            root.picked = zoneRow.ticked ? ids : ids.concat(zoneRow.outputIds);
                        } else {
                            Roon.currentZoneId = zoneRow.modelData.id;
                            root.close();
                        }
                    }
                }
                // Play / pause this zone, whichever zone is selected (the transport commands take a zone).
                DIconButton {
                    id: playPause
                    visible: root.mode === "select"
                    anchors.right: parent.right
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    icon: zoneRow.modelData.state === "playing" || zoneRow.modelData.state === "loading" ? "pause" : "play_arrow"
                    iconFilled: true
                    tooltip: (zoneRow.modelData.state === "playing" ? "Pause " : "Play ") + zoneRow.modelData.name
                    onClicked: Roon.muse("playpause", { zone: zoneRow.modelData.id })
                }
            }
        }
        Item { width: 1; height: Ui.spacingXS }
        Rectangle {
            visible: root.mode === "select" && !!Roon.raatEndpoint.compiled
            width: root.availableWidth
            height: 1
            color: Theme.outlineVariant
            opacity: 0.5
        }
        Rectangle {
            id: raatRow
            visible: root.mode === "select" && !!Roon.raatEndpoint.compiled
            width: root.availableWidth
            height: 52
            radius: Theme.radius("m")
            color: "transparent"
            StateLayer { hovered: rm.containsMouse; pressed: rm.pressed }
            MouseArea {
                id: rm
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: Roon.setRaatEndpointConfig({ enabled: !Roon.raatEndpoint.enabled })
            }
            Row {
                anchors.left: parent.left
                anchors.leftMargin: Ui.spacingM
                anchors.right: raatToggle.left
                anchors.rightMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingM
                DIcon {
                    name: "headphones"
                    color: Roon.raatEndpoint.running ? Theme.primary : Theme.onSurfaceVariant
                    anchors.verticalCenter: parent.verticalCenter
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText {
                        text: "This device (RAAT)"
                        font.weight: Ui.fontWeightMedium
                    }
                    StyledText {
                        text: Roon.raatEndpoint.running ? "Active · " + (Roon.raatEndpoint.backend || "pipewire") : "Off"
                        font.pixelSize: Ui.fontSizeSmall
                        color: Theme.onSurfaceVariant
                    }
                }
            }
            DToggle {
                id: raatToggle
                anchors.right: parent.right
                anchors.rightMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                checked: !!Roon.raatEndpoint.enabled
                onToggled: on => Roon.setRaatEndpointConfig({ enabled: on })
            }
        }
        Item { width: 1; height: Ui.spacingXS }
        // Roon's zone picker footer: Pause all (every zone that can pause; the daemon loops over them).
        DButton {
            visible: root.mode === "select" && (Roon.zones || []).some(z => z.state === "playing")
            anchors.right: parent.right
            variant: "text"
            iconName: "pause"
            text: "Pause all"
            onClicked: { Roon.muse("pauseAllZones"); root.close(); }
        }
        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton {
                visible: root.mode === "select" && (Roon.currentZone.outputs || []).length > 1
                variant: "outlined"
                iconName: "call_split"
                text: "Ungroup"
                onClicked: { Roon.ungroupCurrent(); root.close(); }
            }
            DButton {
                visible: root.mode === "select"
                variant: "tonal"
                iconName: "join"
                text: "Group zones"
                onClicked: root.openIn("group")
            }
            DButton {
                visible: root.mode === "group"
                variant: "text"
                text: "Cancel"
                onClicked: root.close()
            }
            DButton {
                visible: root.mode === "group"
                variant: "filled"
                iconName: "check"
                text: "Save"
                enabled: root.picked.length > 1
                onClicked: { Roon.groupOutputs(root.picked); root.close(); }
            }
        }
    }
}
