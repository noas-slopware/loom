import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ArcFmt.js" as Fmt

// ARC's Downloads: Your Downloads, Smart Downloads and the queue, each row with its state and menu. Downloads play and open
// without the Roon Server.
Kirigami.ScrollablePage {
    id: page
    title: "Downloads"
    property var navArgs: ({})
    property string tab: "manual"
    function reload() {}
    function shotTab(id) { tab = id; }

    readonly property var dl: ArcApi.downloads
    readonly property var counts: ArcApi.counts
    property string sortKey: "dateDownloaded"
    readonly property var sorts: [{ key: "dateDownloaded", text: "Date downloaded" }, { key: "fileSize", text: "File size" }, { key: "downloadFormat", text: "Download format" }]
    readonly property var rows: {
        ArcApi.downloads;   // rows change in place, the prop changes with them
        const m = Roon.arcDownloads, out = [];
        for (let i = 0; i < m.count; ++i) {
            const r = m.get(i), done = r.status === "completed";
            if (tab === "queued" ? !done : done && r.mode === tab)
                out.push(r);
        }
        // Newest and biggest first; the queue keeps its order.
        if (tab !== "queued")
            out.sort((a, b) => sortKey === "fileSize" ? (Number(b.sizeBytes) || 0) - (Number(a.sizeBytes) || 0)
                             : sortKey === "downloadFormat" ? String(a.format || "").localeCompare(String(b.format || ""))
                             : String(b.completedAt || "").localeCompare(String(a.completedAt || "")));
        return out;
    }
    readonly property string stateText: ({
        paused: "Downloads are paused.", outOfStorage: "Downloads stopped: there isn't enough free space.",
        noConnectivity: "You're offline. The queue goes on when your Roon Server is reachable again.", noWifiConnectivity: "Waiting for Wi-Fi."
    })[dl.state] || ""

    actions: [
        Kirigami.Action {
            icon.name: "folder-sync"
            text: "Smart Downloads"
            onTriggered: Router.window.showPage("smartdownloads")
        },
        Kirigami.Action {
            icon.name: page.dl.paused ? "media-playback-start" : "media-playback-pause"
            text: page.dl.paused ? "Resume downloads" : "Pause downloads"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: ArcApi.call("setDownloadsPaused", { on: !page.dl.paused })
        },
        Kirigami.Action {
            icon.name: "view-refresh"
            text: "Retry failed downloads"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: (page.counts.failed || 0) > 0
            onTriggered: ArcApi.call("retryFailedDownloads")
        },
        Kirigami.Action {
            icon.name: "edit-delete-remove"
            text: "Remove failed downloads"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: (page.counts.failed || 0) > 0
            onTriggered: ArcApi.call("removeFailedDownloads")
        },
        Kirigami.Action {
            icon.name: "edit-clear-all"
            text: "Remove queued downloads"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            enabled: (page.counts.queued || 0) > 0
            onTriggered: removeQueued.open()
        }
    ]

    header: ColumnLayout {
        spacing: 0
        PageTabs {
            Layout.fillWidth: true
            tabs: [{ id: "manual", label: "Your downloads" }, { id: "smart", label: "Smart Downloads" },
                   { id: "queued", label: "Queue" + ((page.counts.queued || 0) + (page.counts.failed || 0) > 0 ? " (" + ((page.counts.queued || 0) + (page.counts.failed || 0)) + ")" : "") }]
            currentId: page.tab
            onSelected: id => page.tab = id
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: page.stateText !== "" && (page.counts.queued || 0) > 0
            type: page.dl.state === "outOfStorage" ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            text: page.stateText
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.smallSpacing
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: page.rows.length > 0
            Controls.Label {
                Layout.fillWidth: true
                text: page.rows.length + (page.rows.length === 1 ? " item" : " items")
                      + (page.tab !== "queued" ? " · " + Fmt.bytes(page.rows.reduce((n, r) => n + (Number(r.sizeBytes) || 0), 0)) : "")
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.ToolButton {
                visible: page.tab !== "queued"
                icon.name: "view-sort"
                text: page.sorts.find(s => s.key === page.sortKey).text
                onClicked: sortMenu.popup(this, 0, height)
                SheetMenu {
                    id: sortMenu
                    Repeater {
                        model: page.sorts
                        delegate: Controls.MenuItem {
                            required property var modelData
                            text: modelData.text
                            checkable: true
                            checked: page.sortKey === modelData.key
                            onTriggered: page.sortKey = modelData.key
                        }
                    }
                }
            }
        }
    }

    function statusText(r) {
        if (r.status === "inProgress")
            return Math.round((r.progress || 0) * 100) + " %";
        return ({ completed: "", queued: "Queued", paused: "Paused", waitingToConvert: "Converting to " + Fmt.qualityName(r.quality), failed: r.error || "Failed" })[r.status] || "";
    }
    function openRow(r) {
        if (r.objectType === "album") Router.window.openAlbum(r.objectId);
        else Router.window.openPlaylist(r.objectId);
    }

    ListView {
        id: list
        model: page.rows.length   // by index: a tick of one download doesn't rebuild the list
        reuseItems: true
        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: page.rows.length === 0
            iconName: "folder-download"
            text: page.tab === "queued" ? "Nothing in the queue" : page.tab === "smart" ? "No Smart Downloads yet" : "You haven't downloaded anything yet"
            hint: page.tab === "manual" ? "Choose Download in the menu of an album or a playlist, and it plays without a connection."
                : page.tab === "smart" && !ArcApi.smart.enabled ? "Smart Downloads keep your favorite music on this device by themselves." : ""
            actionText: page.tab === "manual" ? "Browse albums" : page.tab === "smart" && !ArcApi.smart.enabled ? "Set up Smart Downloads" : ""
            actionIcon: page.tab === "manual" ? "media-optical-audio" : "folder-sync"
            onAction: Router.window.showPage(page.tab === "manual" ? "albums" : "smartdownloads")
        }
        delegate: Controls.ItemDelegate {
            id: d
            required property int index
            readonly property var modelData: page.rows[index] || ({})
            readonly property bool done: modelData.status === "completed"
            width: ListView.view.width
            leftPadding: Kirigami.Units.largeSpacing
            rightPadding: Kirigami.Units.smallSpacing
            text: modelData.title || ""
            onClicked: page.openRow(modelData)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.8
                    imageKey: d.modelData.image || ""
                    requestSize: 150
                    fallbackIcon: d.modelData.objectType === "playlist" ? "media-playlist-audio" : "media-optical-audio"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Ui.textGap
                    Controls.Label { Layout.fillWidth: true; text: d.text; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [d.modelData.objectType === "playlist" ? "Playlist" : "", d.modelData.subtitle || "",
                               d.done ? "" : d.modelData.tracksTotal ? d.modelData.tracksTotal + (d.modelData.tracksTotal === 1 ? " track" : " tracks") : ""].filter(t => t !== "").join(" · ")
                        visible: text !== ""
                        elide: Text.ElideRight
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: d.done || d.modelData.status === "failed"
                        text: d.done ? [d.modelData.format || Fmt.qualityName(d.modelData.quality), Fmt.bytes(d.modelData.sizeBytes)].join(" · ") : page.statusText(d.modelData)
                        elide: Text.ElideRight
                        font: Ui.smallFont
                        color: d.done ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.negativeTextColor
                    }
                    Loader {
                        Layout.fillWidth: true
                        active: d.modelData.status === "inProgress"
                        visible: active
                        sourceComponent: Controls.ProgressBar { value: d.modelData.progress || 0 }
                    }
                }
                Controls.Label {
                    visible: !d.done && d.modelData.status !== "failed"
                    text: page.statusText(d.modelData)
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.ToolButton {
                    id: more
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    // A finished one has the album's or playlist's own menu; the queue's rows have theirs.
                    onClicked: {
                        if (d.done)
                            Router.window.openContextMenu(d.modelData.objectType, d.modelData.objectId, { title: d.text, subtitle: d.modelData.subtitle || "", image: d.modelData.image || "" });
                        else {
                            queueMenu.row = d.modelData;
                            queueMenu.popup(more, 0, more.height);
                        }
                    }
                }
            }
        }
    }

    SheetMenu {
        id: queueMenu
        property var row: ({})
        Controls.MenuItem {
            visible: queueMenu.row.status === "failed"
            height: visible ? implicitHeight : 0
            text: "Try again"
            icon.name: "view-refresh"
            onTriggered: ArcApi.download(queueMenu.row.objectType, queueMenu.row.objectId)
        }
        Controls.MenuItem {
            visible: queueMenu.row.mode === "smart"
            height: visible ? implicitHeight : 0
            text: "Keep in downloads"
            icon.name: "document-save"
            onTriggered: ArcApi.download(queueMenu.row.objectType, queueMenu.row.objectId)
        }
        Controls.MenuItem {
            text: "Remove from downloads"
            icon.name: "edit-delete-remove"
            onTriggered: ArcApi.removeDownload(queueMenu.row.objectType, queueMenu.row.objectId)
        }
    }

    Kirigami.PromptDialog {
        id: removeQueued
        title: "Remove queued downloads?"
        subtitle: "Everything waiting to download is taken off the queue."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Remove"; icon.name: "edit-clear-all"; onTriggered: { removeQueued.close(); ArcApi.call("removeQueuedDownloads"); } }
        ]
    }
}
