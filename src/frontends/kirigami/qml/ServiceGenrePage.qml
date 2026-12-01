import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A TIDAL genre or mood opened from its tile (Roon's genre view): the name as the title, then
// New playlists, New albums and New tracks for a genre, or the mood's "New playlists". Each shelf has MORE,
// whose page is titled "New <name> playlists" / " albums" / " tracks" (Roon's desktoptidal.broo). Refresh asks the service
// again, as on the service page.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property var spec: ({ service: "tidal", kind: "genre", name: "", path: "" })
    property int stamp: 0
    title: spec.name || "TIDAL"

    readonly property string serviceId: spec.service || "tidal"
    readonly property var shelfArgs: ({ kind: spec.kind || "genre", name: spec.name || "", path: spec.path || "" })
    readonly property var shelves: spec.kind === "mood"
        ? [{ title: "New playlists", method: "GetMoodPlaylists", kind: "playlists", noun: "playlists" }]
        : [{ title: "New playlists", method: "GetGenrePlaylists", kind: "playlists", noun: "playlists" },
           { title: "New albums", method: "GetGenreAlbums", kind: "albums", noun: "albums" },
           { title: "New tracks", method: "GetGenreTracks", kind: "tracks", noun: "tracks" }]

    function refreshNow() {
        Roon.refreshShelves();
        stamp++;
    }
    function reload() { stamp++; }
    onNavArgsChanged: if (navArgs && navArgs.spec) spec = navArgs.spec

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: "Refresh"
            tooltip: "Refresh (F5)"
            onTriggered: page.refreshNow()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 2

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            ServiceMark { service: page.serviceId; size: Kirigami.Units.gridUnit * 2.4; Layout.alignment: Qt.AlignVCenter }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                text: page.spec.name || ""
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }

        Repeater {
            model: page.shelves
            delegate: ServiceShelf {
                required property var modelData
                Layout.fillWidth: true
                service: page.serviceId
                stamp: page.stamp
                shelfArgs: page.shelfArgs
                method: modelData.method
                title: modelData.title
                moreTitle: "New " + (page.spec.name || "") + " " + modelData.noun
                kind: modelData.kind
                onOpenMore: spec => Router.window.openServiceMore(spec)
            }
        }
    }
}
