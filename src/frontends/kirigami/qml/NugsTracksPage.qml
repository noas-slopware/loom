import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "nugs Tracks" (Roon's component_nugs_view_tracks, SV-44): a plain list, the title and the artist per row. Roon has no
// Core call behind it, the caller hands the list over: Router.window.go("nugstracks", {tracks: [{title, artist, oid?}]}).
// A row with an oid plays on a click and has the track menu.
Kirigami.ScrollablePage {
    id: pg
    title: "nugs Tracks"
    property var navArgs: ({})
    readonly property var tracks: (navArgs && navArgs.tracks) || []
    function reload() {}
    function shotTracks() { navArgs = { tracks: [{ title: "Harry Hood", artist: "Phish" }, { title: "Tweezer", artist: "Phish" }, { title: "Ode to Joy", artist: "Beethoven" }] }; }

    ListView {
        id: list
        clip: true
        model: pg.tracks
        boundsBehavior: Flickable.StopAtBounds
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            enabled: !!modelData.oid
            onPressed: hold.consumed = false
            onClicked: if (!hold.consumed && row.modelData.oid) Roon.trackAction(row.modelData.oid, "now")
            ContextTrigger {
                id: hold
                menuKind: row.modelData.oid ? "track" : ""
                menuOid: row.modelData.oid || ""
                menuContext: "search"
                menuHint: ({ title: row.modelData.title || "", subtitle: row.modelData.artist || "", image: row.modelData.image || "" })
            }
            contentItem: ColumnLayout {
                spacing: 0
                Controls.Label { Layout.fillWidth: true; text: row.modelData.title || ""; elide: Text.ElideRight }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !!row.modelData.artist
                    text: row.modelData.artist || ""
                    elide: Text.ElideRight
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
            }
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pg.tracks.length === 0
            icon.name: "audio-x-generic"
            text: "No tracks available"
        }
    }
}
