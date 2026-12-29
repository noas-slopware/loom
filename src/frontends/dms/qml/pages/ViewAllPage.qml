import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's one-box view-all pages of the artist page (component_all_albums, component_view_all_*): the
// list its opener passed, a "Filter" box ("/" focuses it) and, when the rows are of several kinds,
// tabs per kind; the grid itself is the shared view-all grid (HomeMorePage), the toolbar under its title.
Item {
    id: root
    property string title
    property var rows: []
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    property string query: ""
    property string kindTab: ""
    readonly property var kinds: { const k = []; for (const r of Array.prototype.slice.call(rows || [])) if (r.kind && k.indexOf(r.kind) < 0) k.push(r.kind); return k; }
    readonly property var shown: Array.prototype.slice.call(rows || []).filter(r => (kindTab === "" || r.kind === kindTab)
                                     && (query === "" || [r.title, r.name, r.artist, r.subtitle, r.detail].join(" ").toLowerCase().indexOf(query) >= 0))
    HomeMorePage {
        anchors.fill: parent
        title: root.title
        rows: root.shown
        onOpenAlbum: key => root.openAlbum(key)
        onOpenArtist: key => root.openArtist(key)
        onOpenPlaylist: oid => root.openPlaylist(oid)
        tools: Row {
            spacing: Style.spacingM
            Shortcut { sequence: "/"; enabled: root.visible; onActivated: { filter.forceActiveFocus(); filter.selectAll(); } }
            DSearchField { id: filter; topPadding: 0; bottomPadding: 0; leftIconSize: Style.iconSizeSmall; fieldHeight: Style.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; width: 240; placeholderText: "Filter"; onTextEdited: root.query = text.trim().toLowerCase() }
            ConnectedButtonGroup {
                visible: root.kinds.length > 1
                anchors.verticalCenter: parent.verticalCenter
                buttonHeight: Style.buttonHeightXS
                value: root.kindTab
                options: [{ text: "All", value: "" }].concat(root.kinds.map(k => ({ text: ({ album: "Albums", artist: "Artists", track: "Tracks" })[k] || k, value: k })))
                onSelected: v => root.kindTab = v
            }
        }
    }
}
