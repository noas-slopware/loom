import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The shows of one nugs song or venue (Roon's nugssongreleases.broo / nugsvenuereleases.broo, SV-45 and SV-46).
// Opened from a nugs search hit: Router.window.go("nugsreleases", {kind: "song", song: <title>}) or
// {kind: "venue", id: <venue id>, name: <venue name>}. The header says "Song" (or "Location") and the name, then
// "1 show" / "N shows" and "Live shows" over a grid of show albums; the Filter box (/) narrows the shows. The Core
// pages the list (loomd: shelf nugs/GetSongReleases / GetReleasesByVenues), it is fetched as the page scrolls.
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    readonly property var args: navArgs || ({})
    readonly property bool venue: args.kind === "venue"
    readonly property string heading: venue ? "Location" : "Song"
    readonly property string name: String(venue ? (args.name || "") : (args.song || ""))
    readonly property string method: venue ? "GetReleasesByVenues" : "GetSongReleases"
    readonly property var shelfArgs: venue ? { venues: [args.id], path: String(args.id) } : { song: name, path: name }
    readonly property var model: { pg.stamp; return Roon.shelf("nugs", method, shelfArgs); }
    readonly property real gap: Kirigami.Units.largeSpacing
    readonly property bool compact: root.compact
    readonly property var status: Roon.modelStatus["shelf:nugs/" + method + "/" + (venue ? String(args.id) : name)]
    title: name !== "" ? name : heading

    function reload() { Roon.refreshShelves(); stamp++; }
    property int stamp: 0
    function loadMore() {
        if (model && model.count < model.total && !model.loading)
            Roon.shelfMore("nugs", method, shelfArgs);
    }
    // Screenshot hooks ("nugsreleases@shotSong", "nugsreleases@shotVenue").
    function shotSong() { navArgs = { kind: "song", song: "Harry Hood" }; }
    function shotVenue() { navArgs = { kind: "venue", id: 77, name: "Red Rocks Amphitheatre" }; }
    function activateFilter() { filterField.forceActiveFocus(); }
    onModelChanged: Qt.callLater(loadMore)
    Component.onCompleted: loadMore()

    RowSnapshot { id: snap; rows: pg.model; filter: filterField.text; fields: ["title", "artist", "date", "subtitle", "detail"] }
    // The filter looks at every show, so it asks for the rest of the list.
    Connections {
        target: filterField
        function onTextChanged() { if (filterField.text !== "") pg.loadMore(); }
    }
    Connections {
        target: pg.model
        function onCountChanged() { if (filterField.text !== "") pg.loadMore(); }
    }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Item { Layout.fillWidth: true }
            Kirigami.SearchField {
                id: filterField
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.compact ? 10 : 14)
                placeholderText: "Filter"
            }
        }
    }

    GridView {
        id: view
        readonly property int columns: Math.max(2, Math.floor((width - pg.gap) / (Kirigami.Units.gridUnit * (pg.compact ? 8 : 10) + pg.gap)))
        cellWidth: Math.floor((width - pg.gap) / columns)
        readonly property real inner: cellWidth - pg.gap
        cellHeight: inner + Kirigami.Units.gridUnit * 4.6 + pg.gap
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: snap.items
        onAtYEndChanged: if (atYEnd) pg.loadMore()
        onContentHeightChanged: if (count > 0 && contentHeight <= height) pg.loadMore()
        header: ColumnLayout {
            width: view.width
            spacing: Kirigami.Units.smallSpacing
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: pg.gap
                spacing: 0
                Controls.Label { text: pg.heading; color: Kirigami.Theme.disabledTextColor; font.weight: Font.DemiBold }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: pg.name
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                Controls.Label {
                    visible: pg.model && pg.model.total > 0
                    text: pg.model ? (pg.model.total === 1 ? "1 show" : pg.model.total + " shows") : ""
                    color: Kirigami.Theme.disabledTextColor
                }
                Kirigami.Heading {
                    visible: pg.model && pg.model.total > 0
                    Layout.topMargin: Kirigami.Units.largeSpacing
                    level: 2
                    text: "Live shows"
                }
            }
        }
        delegate: Item {
            id: cell
            required property var modelData
            width: view.cellWidth
            height: view.cellHeight
            AlbumCell {
                x: pg.gap
                width: view.inner
                imageKey: cell.modelData.image || ""
                overline: cell.modelData.date || ""
                title: cell.modelData.title || ""
                subtitle: cell.modelData.artist || ""
                detail: cell.modelData.format || ""
                explicitContent: cell.modelData.explicit === true
                inLibrary: cell.modelData.inLibrary === true
                playable: true
                menuKind: "album"
                menuOid: cell.modelData.oid || ""
                menuKey: cell.modelData.key || ""
                onClicked: root.openAlbum(cell.modelData.key)
                onPlayClicked: Roon.playAlbum(cell.modelData.key, "now")
            }
        }
        footer: Item {
            width: view.width
            height: Kirigami.Units.gridUnit * 3
            Controls.BusyIndicator {
                anchors.centerIn: parent
                running: !!pg.model && (pg.model.loading || pg.model.count < pg.model.total)
                visible: running
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !!pg.model && !pg.model.loading && pg.model.count === 0
            icon.name: pg.status ? "dialog-warning" : "media-optical-audio"
            text: pg.status ? (pg.status.text || "Error loading content") : (pg.venue ? "No releases found for this location" : "No releases found for this song")
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !!pg.model && pg.model.count > 0 && snap.items.length === 0 && !pg.model.loading
            icon.name: "edit-find"
            text: "No matches for \"" + filterField.text + "\""
        }
    }
}
