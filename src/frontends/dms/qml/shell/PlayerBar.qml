import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The player: Roon's footer (docs/roon-app-reference.md) as dux-music's floating pill (PlayerPill) or as a card under the
// page (PlayerCard). What both share is here: the state they show, their popups and the zone dialogs.
Rectangle {
    id: root
    property bool queueOpen: false
    property bool lyricsOpen: false
    signal toggleQueue
    signal toggleLyrics
    signal openNowPlaying
    signal openZoneSettings
    signal openAlbum(string key)
    signal openArtist(string key)

    readonly property var zone: Roon.currentZone
    readonly property var npRaw: Roon.nowPlaying
    // Roon's footer modes: a live radio channel shows the station, an audio input its own lines.
    readonly property string mode: zone.mode || "Track"
    readonly property var channel: zone.channel || ({})
    readonly property var audioInput: zone.audioInput || ({})
    readonly property var np: mode === "Channel" && channel.name ? Object.assign({}, npRaw, { title: channel.name, artist: channel.subtitle || channel.title || "", image: channel.image || npRaw.image })
                            : mode.indexOf("AudioInput") === 0 && (audioInput.twoLine1 || audioInput.oneLine1) ? Object.assign({}, npRaw, { title: audioInput.twoLine1 || audioInput.oneLine1, artist: audioInput.twoLine2 || "", image: audioInput.image || npRaw.image })
                            : npRaw
    readonly property bool trackMode: mode === "Track" || mode === ""
    readonly property var output: zone.outputs && zone.outputs.length ? zone.outputs[0] : null
    readonly property bool playing: zone.state === "playing"
    // Loom ARC streams from far away: while a track is still loading, the play button shows it.
    readonly property bool loading: Roon.arcMode && zone.state === "loading"
    // Roon's transport (brooexposure Zone): Pause shows while playing or loading, enabled by IsPauseAllowed; otherwise
    // Play, enabled whenever there is something to play (play_sensitivity), not by IsPlayAllowed, which lands after the
    // state and greyed Play out for a moment on every pause.
    readonly property bool pauses: zone.state === "playing" || zone.state === "loading"
    readonly property bool playable: mode === "Channel" ? !!zone.channel : mode === "AudioInputTrack" ? !!zone.audioInput
                                   : mode === "AudioInputChannel" ? false : !!npRaw.title
    readonly property bool signalShown: !!np.title && ((Roon.signalPath || ({})).tone || "off") !== "off"
    readonly property bool noZones: (Roon.zones || []).length === 0 && Roon.internalLink === "connected"
    signal openAudioSettings

    function openVolume() { volumePopup.get().open(); }
    // Loom ARC plays on this machine: its outputs are what there is to choose.
    function openZones() { if (Roon.arcMode) outputPicker.get().open(); else zonePicker.get().open(); }
    function openZoneDialog(m) { zoneDialog.get().mode = m; zoneDialog.get().open(); }
    // Screenshot hooks (group B): the zone dialogs and the bar's popups.
    function hookB(which) {
        if (which === "group") zonePicker.get().openIn("group");
        else if (which === "transfer") zonePicker.get().openIn("transfer");
        else if (which === "zonemenu") root.openZoneMenu(root.buttons.zoneAnchor.width / 2, 0);
        else if (which === "osd") osd.show("volume");
        else if (which === "toast") snackbar.show("Playing 12 tracks", "Undo", () => Roon.muse("undo", { zone: Roon.currentZoneId }), false, 6000);
        else if (which === "nag") zoneDialog.get().openNag();
    }
    function zoneHook(which) { if (which !== "advanced") { zoneDialog.get().mode = "settings"; zoneDialog.get().open(); } zoneDialog.get().hook(which); }
    function groupHook(which) { if (which === "why") groupDlg.get().showWhy(); else groupDlg.get().showInfo(); }
    function openDisplays() { displaysDialog.get().open(); }
    function displaysShot(what) { if (what === "menu") displaysDialog.get().shotMenu(); else displaysDialog.get().shotRename(); }
    function openDsp() { if (Roon.arcMode) Window.window.navigate("muse", {}); else dspDialog.get().open(); }
    // Screenshot hook: open MUSE on the first filter of this kind.
    function selectDspKind(k) { const it = (Roon.zoneDsp.items || []).find(i => i.kind === k); if (it) dspDialog.get().pick(it.oid); }
    function dspShot(kind, openAll, y) { dspDialog.get().peqOpenAll = openAll; selectDspKind(kind); Qt.callLater(() => dspDialog.get().scrollEditor(y)); }
    function openSignalPath() { signalPopup.get().openFrom(root.buttons.signalAnchor, stand ? null : root); }
    // Ctrl+Up / Ctrl+Down: Roon's + / - (volumeStep, the comfort limit first) on every endpoint, then the OSD.
    function nudgeVolume(dir) {
        for (const o of (zone.outputs || []))
            if (o.hasVolume || o.controlType === "Incremental")
                Roon.muse("volumeStep", { output: o.id, dir: dir > 0 ? "up" : "down", limit: o.softLimit !== undefined && o.softLimit < o.max && (dir < 0 || (o.volume || 0) < o.softLimit) ? "softlimit" : "hardlimit" });
        osd.show(dir > 0 ? "up" : "down");
    }
    function toggleMute() { if (output) { Roon.toggleMute(output.id); osd.show(output.muted ? "unmuted" : "muted"); } }

    // Roon's Stop: live streams and radio channels (no pause), and audio inputs.
    readonly property bool stopShown: mode === "Channel" || mode.indexOf("AudioInput") === 0 || (playing && zone.canPause === false)
    // A stream that can only skip has Skip in Next's place.
    readonly property bool skipOnly: zone.canNext === false && !!zone.canSkip
    function next() { if (skipOnly) Roon.muse("skip", { zone: Roon.currentZoneId }); else Roon.next(); }
    function cycleLoop() { Roon.setLoop(zone.loop === "disabled" || !zone.loop ? "loop" : zone.loop === "loop" ? "loop_one" : "disabled"); }
    // The controls of the full view while it covers this bar (FullControls): the popups open at their buttons.
    property var stand: null
    // The cover is on its way between the player and the full view (Main).
    property bool artHeld: false
    readonly property var buttons: stand || view.item
    readonly property string volumeIcon: {
        if (!output || !output.hasVolume) return "volume_up";
        if (output.muted) return "volume_off";
        const at = (output.volume - output.min) / Math.max(1, output.max - output.min);
        return at < 0.34 ? "volume_mute" : at < 0.67 ? "volume_down" : "volume_up";
    }
    // Which way the next track's texts slide: Previous sets it back for the change it brings.
    property int slide: 1
    function previous() { slide = -1; slideBack.restart(); Roon.previous(); }
    Timer { id: slideBack; interval: 1500; onTriggered: root.slide = 1 }

    readonly property bool compact: Ui.compact
    readonly property bool floating: Ui.playerLook !== "card"
    // The cover in it: the full view's cover starts from there.
    readonly property Item art: view.item ? view.item.art : null
    implicitHeight: floating ? Style.buttonHeightM + Style.spacingS : compact ? 156 : 96
    height: implicitHeight
    radius: floating ? Style.fullRadius(width, height) : Style.cornerRadiusL
    // Floating over a light pane it is as bright as the rows, or it would sink into the pane.
    color: !floating ? Ui.paneSurface : Style.lightSurfaces ? Style.hostChipSurface : Style.surfaceContainerHighest

    ElevationShadow {
        anchors.fill: parent
        z: -1
        visible: root.floating
        level: Style.elevationLevel3
        fallbackOffset: Style.spacingXS
        targetRadius: root.radius
        targetColor: "transparent"
    }
    // The page under the pill gets no clicks and no hover through it.
    MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: w => w.accepted = false }
    Loader {
        id: view
        anchors.fill: parent
        sourceComponent: root.floating ? pill : card
        Component { id: pill; PlayerPill { bar: root } }
        Component { id: card; PlayerCard { bar: root; covered: !!root.stand } }
    }

    // Popups open right-aligned to their button, above the bar, and stay above it when what is in them grows; `margins`
    // keeps them inside the window. As a phone's sheet they place themselves.
    function placeAbove(popup, button) {
        if (popup.sheet) return;
        popup.x = button.mapToItem(root, button.width, 0).x - popup.width;
        popup.y = (stand ? button.mapToItem(root, 0, 0).y : 0) - popup.height - Style.spacingS;
    }
    Lazy { id: groupDlg; GroupZonesDialog {} }
    Lazy { id: transferDlg; TransferZoneDialog {} }
    Lazy {
        id: zonePicker
        ZonePicker {
            onOpenAudioSettings: root.openAudioSettings()
            onGroupRequested: z => groupDlg.get().begin(z)
            onTransferRequested: z => transferDlg.get().begin(z)
            margins: sheet ? 0 : Style.spacingS   // the phone sheet is full width
            onAboutToShow: root.placeAbove(this, root.buttons.zoneAnchor)
            onHeightChanged: if (visible) root.placeAbove(this, root.buttons.zoneAnchor)
        }
    }
    Lazy {
        id: outputPicker
        ArcOutputPicker {
            margins: sheet ? 0 : Style.spacingS
            onAboutToShow: {
                const p = root.buttons.zoneAnchor.mapToItem(root, root.buttons.zoneAnchor.width, 0);
                x = p.x - width;
                bottomY = (root.stand ? root.buttons.zoneAnchor.mapToItem(root, 0, 0).y : 0) - Style.spacingS;
                y = bottomY - height;
            }
        }
    }
    Lazy {
        id: volumePopup
        VolumePopup {
            margins: sheet ? 0 : Style.spacingS   // the phone sheet is full width
            onAboutToShow: root.placeAbove(this, root.buttons.volumeAnchor)
            onHeightChanged: if (visible) root.placeAbove(this, root.buttons.volumeAnchor)
            onOpenZones: { close(); root.openZones(); }
            onTransferZone: { close(); zonePicker.get().openIn("transfer"); }
            onZoneSettings: { close(); zoneDialog.get().mode = "settings"; zoneDialog.get().open(); }
            onSleepTimer: { close(); zoneDialog.get().mode = "sleep"; zoneDialog.get().open(); }
            onSetLimits: { close(); zoneDialog.get().openNag(); }
            onOpenDisplays: { close(); displaysDialog.get().open(); }
            onOpenDsp: { close(); root.openDsp(); }
        }
    }
    Lazy { id: signalPopup; SignalPathPopup {} }

    // Roon's zone menu (popup_zone_menu) on the zone button's right-click / long-press: Transfer zone,
    // Zone settings, Device setup (one endpoint: its setup; several: "Choose a zone"), MUSE.
    function openZoneMenu(x, y) {
        const p = root.buttons.zoneAnchor.mapToItem(root, x, y);
        zoneMenu.x = Math.min(p.x, root.width - zoneMenu.width);
        zoneMenu.y = p.y - zoneMenu.implicitHeight - Style.spacingXS;
        zoneMenu.open();
    }
    ActionMenu {
        id: zoneMenu
        items: Roon.arcMode ? [{ text: "Outputs", icon: "speaker", action: "outputs" }, { text: "MUSE", icon: "graphic_eq", action: "muse" }] : [
            { text: "Transfer zone", icon: "swap_horiz", action: "transfer", enabled: (Roon.zones || []).length > 1 && root.mode.indexOf("AudioInput") !== 0 },
            { text: "Zone settings", icon: "settings", action: "settings" },
            { text: "Device setup", icon: "tune", action: "device", enabled: (Roon.zoneSetup.endpoints || []).length > 0 },
            { text: "MUSE", icon: "graphic_eq", action: "muse" }
        ]
        onTriggered: a => {
            if (a === "transfer") zonePicker.get().openIn("transfer");
            else if (a === "settings") root.openZoneDialog("settings");
            else if (a === "device") zoneDialog.get().deviceSetup();
            else if (a === "outputs") root.openZones();
            else if (a === "muse") root.openDsp();
        }
    }

    // No zone at all (Roon's footer): "No audio devices found" and the Audio button.
    Rectangle {
        visible: root.noZones
        anchors.fill: parent
        radius: root.radius
        color: root.color
        MouseArea { anchors.fill: parent }
        Row {
            anchors.centerIn: parent
            spacing: Style.spacingL
            LineText { text: "No audio devices found"; font.pixelSize: Style.fontSizeLarge; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            LoomButton { variant: "tonal"; iconName: "speaker"; text: "Audio"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.openZones() }
        }
    }

    // Roon's volume OSD (volume_feedback_panel) after a volume key or mute.
    VolumeOsd { id: osd; zone: root.zone }
    // The app's one snackbar (Main.qml): Roon's play toast and every other message show there (shell/ShellA.qml),
    // one at a time. The radio bar below moves up while it shows.
    property Item snackbar: null
    // Roon Radio's "Coming up in <n> seconds" bar and its popups, above the bar (not over a phone's queue).
    signal openQueuePane
    RadioAlerts {
        id: barAlerts
        comingUp: true
        suppressBar: Ui.compact && root.queueOpen
        width: Math.min(420, root.width)
        anchors.right: parent.right
        y: -height - Style.spacingM - (root.snackbar && root.snackbar.visible ? root.snackbar.height + Style.spacingS : 0)
        onOpenQueue: root.openQueuePane()
    }
    Lazy { id: zoneDialog; ZoneSettingsDialog { parent: Overlay.overlay } }
    Lazy { id: displaysDialog; DisplaysDialog { parent: Overlay.overlay } }
    Lazy { id: dspDialog; DspDialog { parent: Overlay.overlay; onOpenSignalPath: anchor => signalPopup.get().openFrom(anchor) } }
}
