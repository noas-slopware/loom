import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's alert bar (component_alertbar, alertbar.broo:315-550), the in-scope kinds, one at a time at the bottom of the
// page area with a dismiss X: "No internet access" (alerts item no_internet), "Update available" ("Update all",
// "View details"), "You haven't backed up Roon yet!" ("Get started"; its X hides it for good), "Error loading page"
// ("Reload page": a page that says it failed to load, loadFailed + reload()), "Export completed" / "Export failed to
// complete" ("View": the background work dialog with its Exports block).
Kirigami.InlineMessage {
    id: bar
    property var window: null
    property var dismissed: ({})
    Settings {
        id: prefs
        category: "alertbar"
        property bool hideBackupWarning: false
    }

    readonly property var page: window && window.pageStack ? window.pageStack.currentItem : null
    readonly property var netAlert: (Roon.alerts.items || []).find(a => a.id === "no_internet") || null
    readonly property var upd: Roon.updates || ({})
    readonly property var bk: Roon.backups || ({})
    readonly property var ex: Roon.exportRun || ({})
    // No schedule and no backup ever made (the Core's backups status; Roon's exact test is not in the outline: inferred).
    readonly property bool noBackups: !prefs.hideBackupWarning && !!bk.schedules && bk.schedules.length === 0
                                      && !(bk.immediate && bk.immediate.lastSuccessMs > 0)
    // loomd older than this app (Roon.daemonOutdated from the hello reply, base/ApiLevel.h).
    function outdatedOf(m) { return m && m.outdated === true ? m : null; }
    readonly property var daemonOld: outdatedOf(Roon.daemonOutdated)
    // Loom ARC without its server: shown again each time it goes offline.
    readonly property var offline: ArcApi.offline
    onOfflineChanged: if (!offline.active && dismissed.arc_offline) { const d = Object.assign({}, dismissed); delete d.arc_offline; dismissed = d; }
    readonly property var items: {
        const l = [];
        if (daemonOld)
            l.push({ id: "daemon_outdated", type: Kirigami.MessageType.Warning, title: Roon.arcMode ? "Update arcd" : "Update loomd",
                     text: daemonOld.text + " (" + (Roon.arcMode ? "arcd" : "loomd") + " API level " + daemonOld.daemonLevel + ", this app needs " + daemonOld.appLevel + ")" });
        if (offline.active && ArcApi.session.state === "loggedIn")
            l.push({ id: "arc_offline", type: Kirigami.MessageType.Information, title: offline.forced ? "Offline mode is on" : "You're offline",
                     text: offline.forced ? "Only your downloads play." : "Only your downloads play until your Roon Server can be reached again." });
        if (netAlert)
            l.push({ id: "no_internet", type: Kirigami.MessageType.Error, title: netAlert.title || "No internet access",
                     text: netAlert.text || "For the best experience Roon needs access to the Internet. Please check your connection." });
        if (page && page.loadFailed === true && typeof page.reload === "function")
            l.push({ id: "page_reload", type: Kirigami.MessageType.Error, title: "Error loading page", text: "Please check your network connection." });
        if (upd.status === "available")
            l.push({ id: "update_available", type: Kirigami.MessageType.Information, title: "Update available",
                     text: "A software update is available for one or more of your devices." });
        if (!ex.running && (ex.status === "Success" || ex.status === "Failed"))
            l.push({ id: "export_" + ex.status + ":" + (ex.dest || ""), kind: "export", type: ex.status === "Success" ? Kirigami.MessageType.Positive : Kirigami.MessageType.Error,
                     title: ex.status === "Success" ? "Export completed" : "Export failed to complete", text: "" });
        if (noBackups)
            l.push({ id: "no_backups", type: Kirigami.MessageType.Information, title: "You haven't backed up Roon yet!",
                     text: "Regular backups keep your playlists, tags, edits, and play history safe." });
        return l.filter(x => !dismissed[x.id]);
    }
    readonly property var cur: items.length > 0 ? items[0] : null

    visible: !!cur
    type: cur ? cur.type : Kirigami.MessageType.Information
    showCloseButton: true
    text: cur ? (cur.text ? "<b>" + cur.title + "</b><br>" + cur.text : "<b>" + cur.title + "</b>") : ""
    // The X hides the message itself (visible = false): remember it as dismissed and bind again for the next one.
    onVisibleChanged: if (!visible && cur) { dismiss(); visible = Qt.binding(() => !!bar.cur); }
    // The X: hide this one (the backup warning for good, like Roon's registry.hide_backup_warning).
    function dismiss() {
        if (!cur)
            return;
        if (cur.id === "no_backups")
            prefs.hideBackupWarning = true;
        const d = Object.assign({}, dismissed);
        d[cur.id] = true;
        dismissed = d;
    }
    actions: [
        Kirigami.Action {
            text: "Go online"
            visible: !!bar.cur && bar.cur.id === "arc_offline" && !!bar.offline.forced
            onTriggered: ArcApi.call("setOfflineMode", { on: false })
        },
        Kirigami.Action {
            text: "Downloads"
            visible: !!bar.cur && bar.cur.id === "arc_offline"
            onTriggered: bar.window.showPage("downloads")
        },
        Kirigami.Action {
            text: "Update all"
            visible: !!bar.cur && bar.cur.id === "update_available"
            onTriggered: Roon.muse("updatesInstall")
        },
        Kirigami.Action {
            text: "View details"
            visible: !!bar.cur && bar.cur.id === "update_available"
            onTriggered: bar.window.go("settings", { section: "about" })
        },
        Kirigami.Action {
            text: "Get started"
            visible: !!bar.cur && bar.cur.id === "no_backups"
            onTriggered: bar.window.go("settings", { section: "backups" })
        },
        Kirigami.Action {
            text: "Reload page"
            visible: !!bar.cur && bar.cur.id === "page_reload"
            onTriggered: bar.page.reload()
        },
        Kirigami.Action {
            text: "View"
            visible: !!bar.cur && bar.cur.kind === "export"
            onTriggered: bar.window.openAlerts()
        }
    ]
}
