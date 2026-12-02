import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom

// The playlist page's head (Roon's playlist details): the cover (its own image, or the first covers as a
// mosaic) with the edit / add image button, "N Tracks" / the length / the service, the folder link, the
// read-only note, an editorial playlist's description, "more info" and genres, and a smart playlist's
// focus chips with "Edit Focus". Data: playlistInfo, playlistExtras {oid}, smartPlaylistFocus {oid}.
Column {
    id: root
    readonly property var info: Roon.playlistInfo || ({})
    readonly property var ex: Roon.playlistExtras || ({})
    readonly property bool mine: String(ex.oid || "") === String(info.oid || "")
    readonly property var sf: Roon.smartPlaylistFocus || ({})
    readonly property var mosaic: Roon.list("playlist")
    property bool descOpen: false
    spacing: Ui.spacingS
    function load() {
        if (!info.oid) return;
        Roon.muse("playlistExtras", { oid: info.oid });
        if (info.smart) Roon.muse("smartPlaylistFocus", { oid: info.oid });
    }
    Component.onCompleted: load()
    Connections { target: Roon; function onPlaylistInfoChanged() { if (!root.mine) root.load(); } }
    function lengthText(s) {
        s = Math.round(s || 0);
        if (s < 60) return s === 1 ? "1 second" : s + " seconds";
        if (s < 3600) { const m = Math.round(s / 60); return m === 1 ? "1 minute" : m + " minutes"; }
        if (s < 86400) { const h = Math.floor(s / 3600), m = Math.round((s % 3600) / 60); return h + (h === 1 ? " hour" : " hours") + (m ? " " + m + (m === 1 ? " minute" : " minutes") : ""); }
        const d = Math.round(s / 86400); return d === 1 ? "1 day" : d + " days";
    }
    readonly property var serviceName: ({ tidal: "TIDAL", qobuz: "Qobuz", kkbox: "KKBOX", itunes: "iTunes" })[String(ex.type || "").toLowerCase()] || ""

    // Roon's loading state until the playlist arrives.
    Row {
        visible: !root.info.oid || root.info.status === "InProgress"
        spacing: Ui.spacingM
        BusyIndicator { running: parent.visible; width: 32; height: 32 }
        StyledText { text: "Loading playlist..."; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
    }
    // Roon's load error and deleted texts (playlistInfo.status Error / Deleted).
    StyledText {
        visible: root.info.status === "Error" || root.info.status === "Deleted"
        width: parent ? parent.width : 0
        text: root.info.statusText || ""
        color: Theme.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Row {
        spacing: Ui.spacingL
        Item {
            width: 112; height: 112
            CoverArt { visible: root.mine && !!root.ex.hasCustomCover; anchors.fill: parent; imageKey: root.ex.cover || ""; radius: Theme.radius("l") }
            Grid {
                visible: !(root.mine && root.ex.hasCustomCover)
                anchors.fill: parent
                columns: 2
                Repeater {
                    model: 4
                    delegate: CoverArt {
                        required property int index
                        width: 56; height: 56; radius: 0
                        imageKey: { const r = root.mosaic.get(index); return r ? r.image || "" : ""; }
                    }
                }
            }
            // Roon's cover edit / add button (playlists that take a cover, not Smart or read-only).
            DIconButton {
                visible: root.mine && !!root.ex.supportsCover && !root.info.smart && !root.ex.readOnly
                anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Ui.spacingXS
                variant: "tonal"
                icon: root.ex.hasCustomCover ? "edit" : "add_photo_alternate"
                tooltip: root.ex.hasCustomCover ? "Change image" : "Add image"
                onClicked: coverMenu.open()
                DMenu {
                    id: coverMenu
                    items: [{ text: root.ex.hasCustomCover ? "Change image" : "Add image", icon: "image", action: "set" }].concat(root.ex.hasCustomCover ? [{ text: "Remove image", icon: "hide_image", action: "remove" }] : [])
                    onTriggered: a => { if (a === "remove") Roon.muse("playlistCover", { oid: root.info.oid, remove: true }); else if (!Ui.sandboxed) coverFile.open(); }
                }
            }
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: Ui.spacingXS
            StyledText {
                text: [(root.info.tracks === 1 ? "1 Track" : (root.info.tracks || 0) + " Tracks"), root.info.length ? root.lengthText(root.info.length) : "", root.serviceName].filter(x => !!x).join(" / ")
                color: Theme.onSurfaceVariant
            }
            // The playlist's folder (the root shows none).
            LinkText {
                visible: root.mine && !!root.ex.folder
                text: root.ex.folder ? "Folder: " + (root.ex.folder.name || "") : ""
                color: Theme.primary
                onActivated: { const id = String(root.ex.folder.id || ""); Window.window.navigate("playlists", {}); Roon.playlistFolderId = id; }
            }
            StyledText { visible: root.mine && !!root.ex.readOnlyNote; width: 480; text: root.ex.readOnlyNote || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap }
            StyledText { visible: !!root.ex.coverError; text: root.ex.coverError || ""; color: Theme.error; font.pixelSize: Ui.fontSizeSmall }
        }
    }
    // An editorial (Roon curated) playlist: its description (expandable), "more info" and the genres.
    Column {
        visible: root.mine && !!root.ex.editorial
        width: Math.min(760, parent ? parent.width : 760)
        spacing: Ui.spacingXS
        StyledText { width: parent.width; text: root.ex.description || ""; wrapMode: Text.WordWrap; maximumLineCount: root.descOpen ? 1000 : 3; elide: Text.ElideRight }
        Row {
            spacing: Ui.spacingL
            LinkText { visible: (root.ex.description || "").length > 200; text: root.descOpen ? "Show less" : "Read more"; color: Theme.primary; onActivated: root.descOpen = !root.descOpen }
            LinkText { visible: !!root.ex.externalLink; text: "more info"; color: Theme.primary; onActivated: Ui.openWeb(root.ex.externalLink) }
        }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater { model: root.ex.genres || []; delegate: DChip { required property var modelData; text: modelData.name || modelData; onClicked: Window.window.openGenre(modelData.name || modelData) } }
        }
    }
    // A smart playlist: its focus as chips (the kind, the criteria, "Not ..." exclusions), and "Edit Focus".
    Flow {
        visible: !!root.info.smart
        width: parent ? parent.width : 0
        spacing: Ui.spacingS
        StyledText { text: root.sf.kind === "album" ? "Albums" : "Tracks"; font.weight: Ui.fontWeightMedium; height: 32; verticalAlignment: Text.AlignVCenter }
        Repeater {
            model: Array.prototype.slice.call(root.sf.criteria || [])
            delegate: DChip { required property var modelData; enabled: false; text: (modelData.exclude ? "Not " : "") + (modelData.text || modelData.label || modelData.value || String(modelData)) }
        }
        DButton {
            variant: "tonal"; buttonHeight: Ui.buttonHeightXS; iconName: "filter_alt"; text: "Edit Focus"
            onClicked: {
                // Roon's Edit Focus: the playlist's criteria go back into the browser (smartPlaylistEdit), which then offers to
                // save them into the playlist (updateSmartPlaylist).
                const page = root.sf.page || (root.sf.kind === "album" ? "albums" : "tracks");
                Roon.muse("smartPlaylistEdit", { oid: root.info.oid });
                Window.window.editingSmart = { oid: root.info.oid, name: root.info.title || root.sf.name || "", page: page };
                Window.window.navigate(page, {});
            }
        }
    }
    FileDialog {
        id: coverFile
        nameFilters: ["Images (*.png *.jpg *.jpeg)"]
        onAccepted: Roon.muse("playlistCover", { oid: root.info.oid, path: selectedFile.toString().replace(/^file:\/\//, "") })
    }
}
