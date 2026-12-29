import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom
import qs.DCommon.Common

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
    // The page's buttons, under the texts beside the cover.
    default property alias actions: actionCol.data
    spacing: Style.spacingL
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
    LoadingState { compact: true; visible: !root.info.oid || root.info.status === "InProgress"; width: parent ? parent.width : 0; text: "Loading playlist…" }
    // Roon's load error and deleted texts (playlistInfo.status Error / Deleted).
    EmptyState {
        visible: root.info.status === "Error" || root.info.status === "Deleted"
        width: parent ? parent.width : 0
        icon: "error"
        text: root.info.statusText || ""
    }
    // dux-music's detail hero: the cover, the texts and buttons in its middle; under it on a phone.
    Grid {
        id: heroRow
        visible: !!root.info.oid && root.info.status !== "InProgress"
        width: parent.width
        columns: Ui.compact ? 1 : 2
        spacing: Ui.compact ? Style.spacingL : Style.spacingXL
        verticalItemAlignment: Grid.AlignVCenter
        Item {
            id: art
            width: Ui.compact ? Math.min(Ui.heroCover, heroRow.width) : Math.min(Ui.heroCover, heroRow.width / 3)
            height: width
            CoverArt { visible: root.mine && !!root.ex.hasCustomCover; anchors.fill: parent; requestSize: 600; imageKey: root.ex.cover || ""; radius: Style.cornerRadiusL }
            Grid {
                visible: !(root.mine && root.ex.hasCustomCover)
                anchors.fill: parent
                columns: 2
                Repeater {
                    model: 4
                    delegate: CoverArt {
                        required property int index
                        width: art.width / 2; height: width; radius: 0
                        imageKey: { root.mosaic.count; const r = root.mosaic.get(index);   // count: the rows can arrive after the page
                             return r ? r.image || "" : ""; }
                    }
                }
            }
            // Roon's cover edit / add button (playlists that take a cover, not Smart or read-only).
            LoomIconButton {
                visible: root.mine && !!root.ex.supportsCover && !root.info.smart && !root.ex.readOnly
                anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Style.spacingXS
                variant: "tonal"
                iconName: root.ex.hasCustomCover ? "edit" : "add_photo_alternate"
                tooltipText: root.ex.hasCustomCover ? "Change image" : "Add image"
                onClicked: coverMenu.open()
                ActionMenu {
                    id: coverMenu
                    items: [{ text: root.ex.hasCustomCover ? "Change image" : "Add image", icon: "image", action: "set" }].concat(root.ex.hasCustomCover ? [{ text: "Remove image", icon: "hide_image", action: "remove" }] : [])
                    onTriggered: a => { if (a === "remove") Roon.muse("playlistCover", { oid: root.info.oid, remove: true }); else if (!Ui.sandboxed) coverFile.open(); }
                }
            }
        }
        Column {
            id: actionCol
            width: Ui.compact ? heroRow.width : heroRow.width - art.width - Style.spacingXL
            spacing: Style.spacingXS
            LineText {
                width: parent.width
                text: root.info.title || ""
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.titleSize
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                maximumLineCount: 3
            }
            LineText {
                text: [(root.info.tracks === 1 ? "1 Track" : (root.info.tracks || 0) + " Tracks"), root.info.length ? root.lengthText(root.info.length) : "", root.serviceName].filter(x => !!x).join(" / ")
                color: Style.onSurfaceVariant
            }
            // The playlist's folder (the root shows none).
            LinkText {
                visible: root.mine && !!root.ex.folder
                text: root.ex.folder ? "Folder: " + (root.ex.folder.name || "") : ""
                color: Style.primary
                onActivated: { const id = String(root.ex.folder.id || ""); Window.window.navigate("playlists", {}); Roon.playlistFolderId = id; }
            }
            LineText { visible: root.mine && !!root.ex.readOnlyNote; width: Math.min(480, parent.width); text: root.ex.readOnlyNote || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap }
            LineText { visible: !!root.ex.coverError; text: root.ex.coverError || ""; color: Style.error; font.pixelSize: Style.fontSizeSmall }
        }
    }
    // An editorial (Roon curated) playlist: its description (expandable), "more info" and the genres.
    Column {
        visible: root.mine && !!root.ex.editorial
        width: Math.min(760, parent ? parent.width : 760)
        spacing: Style.spacingXS
        LineText { width: parent.width; text: root.ex.description || ""; wrapMode: Text.WordWrap; maximumLineCount: root.descOpen ? 1000 : 3; elide: Text.ElideRight }
        Row {
            spacing: Style.spacingL
            LinkText { visible: (root.ex.description || "").length > 200; text: root.descOpen ? "Show less" : "Read more"; color: Style.primary; onActivated: root.descOpen = !root.descOpen }
            LinkText { visible: !!root.ex.externalLink; text: "more info"; color: Style.primary; onActivated: Ui.openWeb(root.ex.externalLink) }
        }
        Flow {
            width: parent.width
            spacing: Style.spacingS
            Repeater { model: root.ex.genres || []; delegate: LoomChip { required property var modelData; text: modelData.name || modelData; onClicked: Window.window.openGenre(modelData.name || modelData) } }
        }
    }
    // A smart playlist: its focus as chips (the kind, the criteria, "Not ..." exclusions), and "Edit Focus".
    Flow {
        visible: !!root.info.smart
        width: parent ? parent.width : 0
        spacing: Style.spacingS
        LineText { text: root.sf.kind === "album" ? "Albums" : "Tracks"; font.weight: Style.fontWeightMedium; height: 32; verticalAlignment: Text.AlignVCenter }
        Repeater {
            model: Array.prototype.slice.call(root.sf.criteria || [])
            delegate: LoomChip { required property var modelData; enabled: false; text: (modelData.exclude ? "Not " : "") + (modelData.text || modelData.label || modelData.value || String(modelData)) }
        }
        LoomButton {
            variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "filter_alt"; text: "Edit Focus"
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
