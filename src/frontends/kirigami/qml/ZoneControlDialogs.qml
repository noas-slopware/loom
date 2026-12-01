import QtQuick
import QtQuick.Controls as Controls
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

    function openZones(anchor, mode) { zonePicker.openIn(mode || "select", anchor || null); }
    function openVolume(anchor) { volumePopup.anchorItem = anchor || null; volumePopup.open(); }
    function openZoneSettings() { zoneDialog.mode = "settings"; zoneDialog.open(); }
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

    ZonePicker { id: zonePicker; compact: host.compact; barsHeight: host.barsHeight; parent: Controls.Overlay.overlay }
    VolumePopup {
        id: volumePopup
        compact: host.compact
        barsHeight: host.barsHeight
        parent: Controls.Overlay.overlay
        onSleepTimer: host.openSleepTimer()
        onOpenDisplays: host.openDisplays()
        onOpenDsp: host.openDsp()
        onTransferZone: zonePicker.openIn("transfer", volumePopup.anchorItem)
        onZoneSettings: host.openZoneSettings()
    }
    ZoneSettingsDialog { id: zoneDialog; parent: Controls.Overlay.overlay }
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
