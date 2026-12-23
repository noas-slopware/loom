import QtQuick
import QtQuick.Controls.Basic
import Loom
import "ArcFmt.js" as Fmt

// ARC's Downloads: Your Downloads, Smart Downloads and the queue, each row with its state and menu. Downloads play and open
// without the Roon Server.
ListView {
    id: page
    property string tab: "manual"
    function shotTab(id) { tab = id; }
    readonly property real margin: Ui.spacingXL
    readonly property var dl: ArcApi.downloads
    readonly property var counts: ArcApi.counts
    readonly property int waiting: (counts.queued || 0) + (counts.failed || 0)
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
    function statusText(r) {
        if (r.status === "inProgress")
            return Math.round((r.progress || 0) * 100) + " %";
        return ({ completed: "", queued: "Queued", paused: "Paused", waitingToConvert: "Converting to " + Fmt.qualityName(r.quality), failed: r.error || "Failed" })[r.status] || "";
    }
    function openRow(r) {
        if (r.objectType === "album") Window.window.openAlbum(r.objectId);
        else Window.window.openPlaylist(r.objectId);
    }

    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}
    model: rows.length            // the rows themselves change with every tick of a download, the list keeps its place
    spacing: 2

    header: Column {
        x: page.margin
        width: page.width - page.margin * 2
        spacing: Ui.spacingM
        Item {
            width: parent.width
            height: head.height
            PageHeader { id: head; title: "Downloads" }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingS
                DButton { variant: "tonal"; iconName: "auto_awesome"; text: "Smart Downloads"; showLabel: !Ui.compact; tooltip: Ui.compact ? text : ""; onClicked: Window.window.navigate("smartdownloads", {}) }
                DIconButton {
                    id: moreButton
                    variant: "tonal"
                    icon: "more_horiz"
                    tooltip: "More"
                    onClicked: moreMenu.open()
                    DMenu {
                        id: moreMenu
                        x: moreButton.width - width
                        y: moreButton.height + Ui.spacingXS
                        items: [
                            { text: page.dl.paused ? "Resume downloads" : "Pause downloads", icon: page.dl.paused ? "play_arrow" : "pause", action: "pause" },
                            { text: "Retry failed downloads", icon: "refresh", action: "retry", enabled: (page.counts.failed || 0) > 0 },
                            { text: "Remove failed downloads", icon: "delete", action: "failed", enabled: (page.counts.failed || 0) > 0 },
                            { text: "Remove queued downloads", icon: "clear_all", action: "queued", enabled: (page.counts.queued || 0) > 0 }
                        ]
                        onTriggered: a => {
                            if (a === "pause") ArcApi.call("setDownloadsPaused", { on: !page.dl.paused });
                            else if (a === "retry") ArcApi.call("retryFailedDownloads");
                            else if (a === "failed") ArcApi.call("removeFailedDownloads");
                            else if (a === "queued") removeQueued.open();
                        }
                    }
                }
            }
        }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater {
                model: [{ id: "manual", text: "Your downloads" }, { id: "smart", text: "Smart Downloads" }, { id: "queued", text: "Queue" + (page.waiting > 0 ? " (" + page.waiting + ")" : "") }]
                delegate: DChip { required property var modelData; text: modelData.text; selected: page.tab === modelData.id; onClicked: page.tab = modelData.id }
            }
        }
        Rectangle {
            id: notice
            readonly property bool error: page.dl.state === "outOfStorage"
            visible: page.stateText !== "" && (page.counts.queued || 0) > 0
            width: parent.width
            height: noticeText.implicitHeight + Ui.spacingM * 2
            radius: Theme.radius("l")
            color: error ? Theme.errorContainer : Theme.secondaryContainer
            readonly property color ink: error ? Theme.onErrorContainer : Theme.onSecondaryContainer
            DIcon { x: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; name: notice.error ? "error" : "info"; color: notice.ink }
            StyledText { id: noticeText; x: Ui.spacingL * 2 + Ui.iconSize; width: parent.width - x - Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; text: page.stateText; color: notice.ink; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Item {
            visible: page.rows.length > 0
            width: parent.width
            height: Ui.buttonHeightXS
            StyledText {
                anchors.verticalCenter: parent.verticalCenter
                text: page.rows.length + (page.rows.length === 1 ? " item" : " items") + (page.tab !== "queued" ? " · " + Fmt.bytes(page.rows.reduce((n, r) => n + (Number(r.sizeBytes) || 0), 0)) : "")
                color: Theme.onSurfaceVariant
            }
            DButton {
                id: sortButton
                visible: page.tab !== "queued"
                anchors.right: parent.right
                variant: "text"
                buttonHeight: Ui.buttonHeightXS
                iconName: "sort"
                text: page.sorts.find(s => s.key === page.sortKey).text
                onClicked: sortMenu.open()
                DMenu {
                    id: sortMenu
                    x: sortButton.width - width
                    y: sortButton.height + Ui.spacingXS
                    items: [{ text: "Sort by", header: true }].concat(page.sorts.map(s => ({ text: s.text, action: s.key, checked: s.key === page.sortKey })))
                    onTriggered: a => page.sortKey = a
                }
            }
        }
        EmptyState {
            visible: page.rows.length === 0
            width: parent.width
            icon: "download"
            text: page.tab === "queued" ? "Nothing in the queue" : page.tab === "smart" ? "No Smart Downloads yet" : "You haven't downloaded anything yet"
            hint: page.tab === "manual" ? "Choose Download in the menu of an album or a playlist, and it plays without a connection."
                : page.tab === "smart" && !ArcApi.smart.enabled ? "Smart Downloads keep your favorite music on this device by themselves." : ""
            actionText: page.tab === "manual" ? "Browse albums" : page.tab === "smart" && !ArcApi.smart.enabled ? "Set up Smart Downloads" : ""
            actionIcon: page.tab === "manual" ? "album" : "auto_awesome"
            onAction: Window.window.navigate(page.tab === "manual" ? "albums" : "smartdownloads", {})
        }
        Item { width: 1; height: 1 }
    }
    footer: Item { width: 1; height: Ui.spacingXXL }

    delegate: Item {
        id: d
        required property int index
        readonly property var r: page.rows[index] || ({})
        readonly property bool done: r.status === "completed"
        readonly property bool failed: r.status === "failed"
        readonly property var hint: ({ title: r.title || "", subtitle: r.subtitle || "", image: r.image || "" })
        width: ListView.view.width
        height: 80
        ListRow {
            id: row
            x: page.margin
            width: parent.width - page.margin * 2
            height: parent.height
            first: d.index === 0
            last: d.index === page.rows.length - 1
            menuKind: d.done ? d.r.objectType : ""
            menuOid: d.r.objectId || ""
            menuHint: d.hint
            onClicked: page.openRow(d.r)
            CoverArt {
                id: cover
                width: 56
                height: 56
                anchors.verticalCenter: parent.verticalCenter
                radius: Theme.radius("s")
                imageKey: d.r.image || ""
                requestSize: 150
                placeholderIcon: d.r.objectType === "playlist" ? "queue_music" : "album"
            }
            Column {
                anchors.left: cover.right
                anchors.leftMargin: Ui.spacingL
                anchors.right: state.left
                anchors.rightMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                StyledText { width: parent.width; text: d.r.title || ""; font.pixelSize: Ui.fontSizeLarge }
                StyledText {
                    width: parent.width
                    visible: text !== ""
                    text: [d.r.objectType === "playlist" ? "Playlist" : "", d.r.subtitle || "",
                           d.done || !d.r.tracksTotal ? "" : d.r.tracksTotal + (d.r.tracksTotal === 1 ? " track" : " tracks")].filter(t => t !== "").join(" · ")
                    color: Theme.onSurfaceVariant
                }
                StyledText {
                    width: parent.width
                    visible: d.done || d.failed
                    text: d.done ? [d.r.format || Fmt.qualityName(d.r.quality), Fmt.bytes(d.r.sizeBytes)].join(" · ") : page.statusText(d.r)
                    font.pixelSize: Ui.fontSizeSmall
                    color: d.done ? Theme.onSurfaceVariant : Theme.error
                }
                Rectangle {
                    visible: d.r.status === "inProgress"
                    width: parent.width
                    height: 4
                    radius: 2
                    color: Theme.surfaceContainerHighest
                    Rectangle { height: parent.height; radius: 2; color: Theme.primary; width: parent.width * Math.max(0, Math.min(1, d.r.progress || 0)) }
                }
            }
            StyledText { id: state; anchors.right: more.left; anchors.rightMargin: text === "" ? 0 : Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; text: d.done || d.failed ? "" : page.statusText(d.r); color: Theme.onSurfaceVariant }
            DIconButton {
                id: more
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "more_horiz"
                tooltip: "More"
                // A finished one has the album's or playlist's own menu; the queue's rows have theirs.
                onClicked: {
                    if (d.done) Window.window.openItemMenu(d.r.objectType, d.r.objectId, more, d.hint);
                    else rowMenu.open();
                }
                DMenu {
                    id: rowMenu
                    x: more.width - width
                    y: more.height
                    items: [].concat(d.failed ? [{ text: "Try again", icon: "refresh", action: "keep" }] : [],
                                     d.r.mode === "smart" && !d.failed ? [{ text: "Keep in downloads", icon: "download_done", action: "keep" }] : [],
                                     [{ text: "Remove from downloads", icon: "delete", action: "remove" }])
                    onTriggered: a => { if (a === "keep") ArcApi.download(d.r.objectType, d.r.objectId); else ArcApi.removeDownload(d.r.objectType, d.r.objectId); }
                }
            }
        }
    }

    ConfirmDialog {
        id: removeQueued
        heading: "Remove queued downloads?"
        message: "Everything waiting to download is taken off the queue."
        confirmText: "Remove"
        onConfirmed: ArcApi.call("removeQueuedDownloads")
    }
}
