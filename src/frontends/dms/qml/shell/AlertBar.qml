import QtQuick
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's alert bar (component_alertbar, alertbar.broo:315-550): one strip at the bottom of the page with an icon, the
// title and message, Roon's buttons and a dismiss X. Kinds: no internet, an update for the Core, no backups yet
// ("Get started"; its X hides it for good), a page that failed to load ("Reload page"), and a finished export.
Rectangle {
    id: root
    signal openSettings(string tab)
    signal reloadPage
    signal viewExports
    signal openDownloads
    // Loom ARC without its server: shown again each time it goes offline.
    readonly property var offline: ArcApi.offline
    onOfflineChanged: if (!offline.active && dismissed.arc_offline) { const d = Object.assign({}, dismissed); delete d.arc_offline; dismissed = d; }
    Settings { id: store; category: "alertbar"; property bool hideBackupWarning: false }
    property var dismissed: ({})
    readonly property var ex: Roon.exportRun || ({})
    // An export that finished while Loom runs (not the last one loomd still holds from before): Roon's alert shows once.
    property string seenStatus: "?"
    readonly property string exStatus: ex.status || ""
    onExStatusChanged: if (seenStatus === "?" || ex.running) seenStatus = ex.running ? "" : exStatus
    Component.onCompleted: if (seenStatus === "?" && exStatus !== "") seenStatus = exStatus
    readonly property bool exportNew: exStatus !== "" && seenStatus !== "?" && exStatus !== seenStatus
    readonly property var bk: Roon.backups || ({})
    readonly property bool neverBackedUp: (bk.schedules || []).length === 0 && !((bk.immediate || {}).lastSuccessMs > 0) && bk.restoreSupported !== undefined
    readonly property bool pageFailed: Object.keys(Roon.modelStatus || {}).some(k => !!(Roon.modelStatus[k] || {}).network)
    readonly property var items: [].concat(
        root.offline.active && ArcApi.session.state === "loggedIn" ? [{ id: "arc_offline", icon: "cloud_off", title: root.offline.forced ? "Offline mode is on" : "You're offline",
            text: root.offline.forced ? "Only your downloads play." : "Only your downloads play until your Roon Server can be reached again.",
            buttons: (root.offline.forced ? [["Go online", "online"]] : []).concat([["Downloads", "downloads"]]) }] : [],
        (Roon.alerts.items || []).some(a => a.id === "no_internet") ? [{ id: "no_internet", icon: "wifi_off", error: true, title: "No internet access", text: "For the best experience your Roon Server needs access to the Internet. Please check your connection." }] : [],
        Roon.updates.status === "available" ? [{ id: "update_available", icon: "system_update", title: "Update available", text: "A software update is available for one or more of your devices.", buttons: [["Update all", "update"], ["View details", "about"]] }] : [],
        root.neverBackedUp && !store.hideBackupWarning ? [{ id: "no_backups", icon: "backup", title: "You haven't backed up your Roon Server yet!", text: "Regular backups keep your playlists, tags, edits, and play history safe.", buttons: [["Get started", "backups"]] }] : [],
        root.pageFailed ? [{ id: "page_reload", icon: "error", error: true, title: "Error loading page", text: "Please check your network connection.", buttons: [["Reload page", "reload"]] }] : [],
        root.exportNew && root.ex.status === "Success" ? [{ id: "export_completed", icon: "task_alt", title: "Export completed", text: "", buttons: [["View", "exports"]] }] : [],
        root.exportNew && root.ex.status === "Failed" ? [{ id: "export_failed", icon: "error", error: true, title: "Export failed to complete", text: "", buttons: [["View", "exports"]] }] : []
    ).filter(i => !root.dismissed[i.id])
    readonly property var it: items.length ? items[0] : null
    function act(a) {
        if (a === "update") Roon.muse("updatesInstall", {});
        else if (a === "about") root.openSettings("about");
        else if (a === "backups") root.openSettings("backups");
        else if (a === "reload") root.reloadPage();
        else if (a === "exports") root.viewExports();
        else if (a === "online") ArcApi.call("setOfflineMode", { on: false });
        else if (a === "downloads") root.openDownloads();
    }
    function dismiss() {
        if (!it) return;
        if (it.id === "no_backups") store.hideBackupWarning = true;
        const d = Object.assign({}, dismissed);
        d[it.id] = true;
        dismissed = d;
    }
    visible: !!it
    height: visible ? Math.max(56, flow.height + Style.spacingM * 2) : 0
    radius: Style.cornerRadiusL
    color: it && it.error ? Style.errorContainer : Style.secondaryContainer
    readonly property color ink: it && it.error ? Style.onErrorContainer : Style.onSecondaryContainer
    DIcon { id: icon; size: Style.iconSize; x: Style.spacingL; anchors.verticalCenter: parent.verticalCenter; name: root.it ? root.it.icon : ""; color: root.ink }
    Flow {
        id: flow
        anchors.left: icon.right; anchors.leftMargin: Style.spacingM
        anchors.right: close.left; anchors.rightMargin: Style.spacingS
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingM
        Column {
            width: Math.min(flow.width, Math.max(240, flow.width - btns.width - Style.spacingM))
            LineText { width: parent.width; text: root.it ? root.it.title : ""; font.weight: Style.fontWeightMedium; color: root.ink }
            LineText { width: parent.width; visible: text !== ""; text: root.it ? root.it.text : ""; color: root.ink; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Row {
            id: btns
            spacing: Style.spacingS
            Repeater {
                model: root.it ? (root.it.buttons || []) : []
                delegate: LoomButton { required property var modelData; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: modelData[0]; onClicked: root.act(modelData[1]) }
            }
        }
    }
    LoomIconButton { id: close; anchors.right: parent.right; anchors.rightMargin: Style.spacingXS; anchors.verticalCenter: parent.verticalCenter; iconName: "close"; tooltipText: "Dismiss"; onClicked: root.dismiss() }
}
