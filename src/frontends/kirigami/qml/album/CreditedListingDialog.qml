import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_credits_track_listing`, opened from a credits tile: the person's name (a link to their page),
// "Credited on " + the album title, and the tracks that person is credited on (album.credited[].tracks), each row a TrackRow
// (number, play, pick marker, now playing, title, credits, heart / ban, length, More). A tap plays the listed tracks from
// here (playSelection {kind: "track", oids, how: "now"}).
SheetDialog {
    id: root
    property var person: ({})
    property var album: ({})
    signal showTracks(var person)

    readonly property var ids: (person.tracks || []).map(String)
    readonly property var rows: (album.tracks || []).filter(t => ids.indexOf(String(t.oid)) >= 0)

    title: person.name || ""
    preferredWidth: Kirigami.Units.gridUnit * 36
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Show only these tracks"
            icon.name: "view-filter"
            onTriggered: { const p = root.person; root.close(); root.showTracks(p); }
        },
        Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() }
    ]
    padding: 0

    ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            PersonAvatar {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                name: root.person.name || ""
                imageKey: root.person.image || ""
                requestSize: 120
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label {
                    Layout.fillWidth: true
                    text: root.person.name || ""
                    color: Kirigami.Theme.linkColor
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                    elide: Text.ElideRight
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: { const k = root.person.key; root.close(); if (k) Router.go("artist", k); } }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    text: "Credited on " + (root.album.title || "")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Repeater {
            model: root.rows
            delegate: TrackRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                track: modelData
                albumArtists: root.album.artists || []
                showNumber: true
                multiDisc: !!root.album.multiDisc
                context: "albumTrack"
                menuHint: ({ subtitle: root.album.artist || "", image: root.album.image || "", albumKey: root.album.key || "" })
                onActivated: Roon.muse("playSelection", { kind: "track", oids: root.rows.slice(index).map(t => String(t.oid)), how: "now" })
            }
        }
    }
}
