import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// A Home shelf's MORE page: every item of the shelf in a grid (albums, tracks, artists, playlists).
DFlickable {
    id: root
    property string title
    property var rows: []
    property Component tools: null
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    readonly property real margin: Style.spacingXL
    readonly property real gap: Style.spacingXL
    readonly property int columns: Math.max(2, Math.floor((width - margin * 2 + gap) / (Ui.coverCell + gap)))
    readonly property real cell: (width - margin * 2 - gap * (columns - 1)) / columns

    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingXL
        PageHeader { title: root.title; subtitle: root.rows.length + (root.rows.length === 1 ? " item" : " items") }
        // A page's own toolbar (View all's filter and kind tabs), under the title as on every page.
        Loader { active: root.tools !== null; visible: active; sourceComponent: root.tools }
        Flow {
            width: parent.width
            spacing: root.gap
            Repeater {
                model: root.rows
                delegate: AlbumCell {
                    id: c
                    required property var modelData
                    readonly property string kind: modelData.kind || ""
                    width: root.cell
                    circle: kind === "artist"
                    imageKey: modelData.image || ""
                    rating: modelData.rating !== undefined ? modelData.rating : -1
                    row: modelData
                    isPick: !!modelData.isPick
                    title: modelData.title || modelData.name || ""
                    subtitle: kind === "track" ? "on " + (modelData.detail || "") : (modelData.artist || modelData.subtitle || "")
                    detail: kind === "track" ? "by " + (modelData.subtitle || "") : (modelData.format || modelData.when || "")
                    onClicked: {
                        if (kind === "playlist" || (!kind && modelData.oid && !modelData.key)) root.openPlaylist(modelData.oid);
                        else if (kind === "artist") root.openArtist(modelData.key);
                        else if (kind === "track") root.openAlbum(modelData.albumKey);
                        else Window.window.openAlbum(modelData.key, modelData.openFrom);
                    }
                    menuKind: !modelData.oid ? "" : ["album", "track", "artist", "playlist"].indexOf(kind) >= 0 ? kind : ""
                    menuOid: modelData.oid || ""
                    menuHint: ({ title: modelData.title || modelData.name || "", subtitle: modelData.artist || modelData.subtitle || "", image: modelData.image || "", albumKey: modelData.key || "", round: kind === "artist" })
                    playable: kind === "album" || kind === "playlist" || (kind === "track" && !!modelData.oid)
                    onPlayClicked: {
                        if (kind === "playlist") Roon.playHome("playlist", modelData.oid);
                        else if (kind === "track") Roon.trackAction(modelData.oid, "now");
                        else Roon.playAlbum(modelData.key, "now");
                    }
                }
            }
        }
    }
}
