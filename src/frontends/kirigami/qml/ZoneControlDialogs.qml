import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Hosts the zone popups and dialogs (zone picker, volume, zone settings, sleep timer, MUSE,
// Displays, Now Playing Customize) and the bookmarks (stored here, {name, page, args}).
// compact: Main's phone layout (popups span the window's width).
Item {
    id: host
    property bool compact: false
    property real barsHeight: 0

    function openZones(anchor, mode) {
        if (mode === "group") openGroup();
        else if (mode === "transfer") openTransfer();
        else zonePicker.openIn("select", anchor || null);
    }
    function openGroup() { groupDialog.openFor(Roon.currentZoneId); }
    function openTransfer() { transferDialog.openFor(Roon.currentZoneId); }
    function openZoneInfo(zoneId) { zoneInfo.openFor(zoneId); }
    // Zone settings' audio device cards and Settings > Audio (group B).
    function openDeviceInfo(device) { deviceInfo.openFor(device); }
    function openAutoStandby(endpoint) { autoStandby.openFor(endpoint); }
    function openVolumeLimits(endpoint, output) { volumeLimits.openFor(endpoint, output); }
    function openDeviceSetup(endpointOid) { deviceSetup.openFor(endpointOid); }
    function openDeviceSetupForDevice(deviceOid) { deviceSetup.openForDevice(deviceOid); }
    // The zone menu's "Device setup": one endpoint goes straight in, several ask "Choose a zone" first.
    function openZoneDeviceSetup() {
        const eps = (Roon.zoneSetup && Roon.zoneSetup.endpoints) || [];
        if (eps.length === 1) deviceSetup.openFor(eps[0].oid);
        else if (eps.length > 1) endpointChooser.open();
    }
    function openZoneMenu(anchor) {
        if (anchor) zoneMenu.popup(anchor, 0, -zoneMenu.implicitHeight);
        else zoneMenu.popup();
    }
    // Volume keys (Ctrl+Up / Ctrl+Down / Ctrl+M): Roon's volume step and its OSD (volume_feedback_panel).
    function volumeKey(dir) {
        const outs = (Roon.currentZone.outputs || []).filter(o => o.available !== false && (o.hasVolume || o.controlType === "Incremental"));
        for (const o of outs) {
            const soft = o.softLimit !== undefined && o.softLimit !== null && o.softLimit < o.hardMax;
            Roon.muse("volumeStep", { output: o.id, dir: dir, limit: soft && (dir === "down" || Number(o.volume) < Number(o.softLimit)) ? "softlimit" : "hardlimit" });
        }
        osd.show(dir === "up" ? "+" : "-", false);
    }
    function muteKey() {
        const o = (Roon.currentZone.outputs || [])[0];
        if (!o) return;
        Roon.toggleMute(o.id);
        osd.show(o.muted ? "Unmuted" : "Muted", !o.muted);
    }
    Controls.Popup {
        id: osd
        parent: Controls.Overlay.overlay
        property string text
        property bool muted
        readonly property var outs: Roon.currentZone.outputs || []
        readonly property var o: outs[0] || ({})
        function show(dirText, mutedNow) {
            muted = dirText === "Muted" || (dirText !== "Unmuted" && !!o.muted);
            text = dirText === "Muted" || dirText === "Unmuted" ? dirText
                 : outs.length > 1 ? "Grouped volume"
                 : !o.hasVolume && o.controlType !== "Incremental" ? "Volume control is fixed"
                 : o.controlType === "Incremental" ? dirText : "";
            open();
            osdTimer.restart();
        }
        x: parent ? (parent.width - width) / 2 : 0
        y: parent ? parent.height * 0.35 : 0
        modal: false
        focus: false
        closePolicy: Controls.Popup.NoAutoClose
        padding: Kirigami.Units.largeSpacing * 2
        Timer { id: osdTimer; interval: 1200; onTriggered: osd.close() }
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                source: osd.muted ? "audio-volume-muted" : "audio-volume-high"
            }
            Kirigami.Heading {
                level: 1
                // The live level for one endpoint with a slider, else Roon's word.
                text: osd.text !== "" ? osd.text
                    : osd.o.controlType === "HiddenNumber" ? ""
                    : (Math.round(Number(osd.o.volume) * 10) / 10) + (osd.o.controlType === "DigitalAttenuationDb" ? " dB" : "")
            }
        }
    }

    // After every play action Roon's toast says what happened, with "Undo" while the zone can undo (win_undo_play).
    Connections {
        target: Roon
        function onPlayFeedbackChanged() {
            const f = Roon.playFeedback || {};
            if (!f.text || !Router.window) return;
            const z = (Roon.zones || []).find(x => x.id === (f.zone || Roon.currentZoneId)) || {};
            if (f.undo && z.canUndo)
                Router.window.showPassiveNotification(f.text, "long", "Undo", () => Roon.muse("undo", { zone: f.zone || Roon.currentZoneId }));
            else
                Router.window.showPassiveNotification(f.text, "short");
        }
    }

    // Roon's play errors arrive as messages (Main shows them); "No Audio device selected! Choose an output below, then
    // try again." also opens the zone picker so an output can be chosen at once.
    Connections {
        target: Roon
        function onMessage(text) {
            if (String(text).indexOf("No Audio device selected!") === 0)
                zonePicker.openIn("select", null);
        }
    }

    // Screenshot hooks ("zd-<function>" in Main.qml).
    function shotOsd() { osd.show("+", false); osdTimer.stop(); }
    function shotDevicePicker() { openZoneDeviceSetup(); deviceSetup.shotPicker(); }
    function shotWhy() { openGroup(); groupDialog.shotWhy(); }
    function shotIcons() { openZoneSettings(); zoneDialog.shotIcons(); }
    function shotLimits() { const e = ((Roon.zoneSetup && Roon.zoneSetup.endpoints) || [])[0]; if (e) openVolumeLimits(e, (Roon.currentZone.outputs || [])[0]); }
    function shotStandby() { const e = ((Roon.zoneSetup && Roon.zoneSetup.endpoints) || [])[0]; if (e) openAutoStandby(e); }
    function shotDeviceInfo() { for (const g of (Roon.audioDevices || [])) for (const d of (g.devices || [])) if (d.hasDeviceInfo) { openDeviceInfo(d); return; } }
    function openVolumeLimitsNag() { zoneDialog.mode = "settings"; zoneDialog.limitsTip = true; zoneDialog.open(); }
    function openVolume(anchor) { volumePopup.anchorItem = anchor || null; volumePopup.open(); }
    function openZoneSettings() { zoneDialog.mode = "settings"; zoneDialog.limitsTip = false; zoneDialog.open(); }
    function openSleepTimer() { zoneDialog.mode = "sleep"; zoneDialog.open(); }
    function openDsp() { if (Router.window) Router.window.showPage("muse", ""); }
    function openSignalPath(anchor) { signalPopup.openAt(anchor || null); }
    function openDisplays() { displaysDialog.open(); }
    function openNpCustomize() { npCustomize.open(); }
    // page + args of the page to bookmark (a string third argument = an old-style key).
    function openAddBookmark(suggested, page, args) {
        bookmarksDialog.pendingPage = page || "home";
        bookmarksDialog.pendingArgs = typeof args === "string" ? (args ? { key: args } : {}) : (args || {});
        bookmarksDialog.suggestedName = suggested || "";
        bookmarksDialog.mode = "add";
        bookmarksDialog.open();
    }
    function openManageBookmarks() { bookmarksDialog.mode = "manage"; bookmarksDialog.open(); }

    Settings {
        id: bmStore
        category: "bookmarks"
        property string items: "[]"
    }
    readonly property var bookmarks: {
        try { return JSON.parse(bmStore.items || "[]"); } catch (e) { return []; }
    }
    function saveBookmarks(list) { bmStore.items = JSON.stringify(list || []); }

    ZonePicker { id: zonePicker; compact: host.compact; barsHeight: host.barsHeight; dialogs: host; parent: Controls.Overlay.overlay }
    ZoneGroupDialog { id: groupDialog; dialogs: host; parent: Controls.Overlay.overlay }
    ZoneTransferDialog { id: transferDialog; parent: Controls.Overlay.overlay }
    ZoneInfoDialog { id: zoneInfo; parent: Controls.Overlay.overlay }
    AudioDeviceInfoDialog { id: deviceInfo; parent: Controls.Overlay.overlay }
    AutoStandbyDialog { id: autoStandby; parent: Controls.Overlay.overlay }
    VolumeLimitsDialog { id: volumeLimits; parent: Controls.Overlay.overlay }
    DeviceSetupDialog { id: deviceSetup; parent: Controls.Overlay.overlay }
    EndpointChooserDialog { id: endpointChooser; parent: Controls.Overlay.overlay; onChosen: oid => deviceSetup.openFor(oid) }
    // Roon's zone menu (popup_zone_menu) from the footer's zone control (right click or long press).
    SheetMenu {
        id: zoneMenu
        Controls.MenuItem {
            visible: (Roon.zones || []).length > 1
            height: visible ? implicitHeight : 0
            enabled: Roon.currentZone.mode !== "AudioInputTrack" && Roon.currentZone.mode !== "AudioInputChannel"
            icon.name: "exchange-positions"
            text: "Transfer zone"
            onTriggered: host.openTransfer()
        }
        Controls.MenuItem { icon.name: "configure"; text: "Zone settings"; onTriggered: host.openZoneSettings() }
        Controls.MenuItem {
            visible: ((Roon.zoneSetup && Roon.zoneSetup.endpoints) || []).length > 0
            height: visible ? implicitHeight : 0
            icon.name: "audio-card"
            text: "Device setup"
            onTriggered: host.openZoneDeviceSetup()
        }
        Controls.MenuItem {
            visible: !!Roon.currentZoneId
            height: visible ? implicitHeight : 0
            icon.name: "view-media-equalizer"
            text: "MUSE"
            onTriggered: host.openDsp()
        }
    }
    VolumePopup {
        id: volumePopup
        compact: host.compact
        barsHeight: host.barsHeight
        parent: Controls.Overlay.overlay
        onSleepTimer: host.openSleepTimer()
        onOpenDisplays: host.openDisplays()
        onOpenDsp: host.openDsp()
        onTransferZone: host.openTransfer()
        onZoneSettings: host.openZoneSettings()
        onLimitsNag: host.openVolumeLimitsNag()
    }
    ZoneSettingsDialog { id: zoneDialog; dialogs: host; parent: Controls.Overlay.overlay }
    DisplaysDialog { id: displaysDialog; parent: Controls.Overlay.overlay }
    SignalPathPopup { id: signalPopup; compact: host.compact; parent: Controls.Overlay.overlay }
    NpCustomizeDialog { id: npCustomize; parent: Controls.Overlay.overlay }
    BookmarksDialog {
        id: bookmarksDialog
        parent: Controls.Overlay.overlay
        property string pendingPage: "home"
        property var pendingArgs: ({})
        bookmarks: host.bookmarks
        onAdded: name => host.saveBookmarks(host.bookmarks.concat([{ name: name, page: pendingPage, args: pendingArgs }]))
        onChanged: list => host.saveBookmarks(list)
    }
}
