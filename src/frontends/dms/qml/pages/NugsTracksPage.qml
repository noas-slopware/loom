import QtQuick
import QtQuick.Controls.Basic
import Loom

// "nugs Tracks" (Roon's component_nugs_view_tracks, SV-44): a plain list, the title and the artist per row, "No tracks
// available" when empty. Roon has no Core call behind it: the caller hands the list over,
// win.navigate("nugstracks", { tracks: [{ title, artist, oid? }] }). A row with an oid plays on a click and has the track menu.
Item {
    id: root
    property var tracks: []
    signal trackMenu(string oid, var item)
    readonly property real margin: Ui.spacingXL
    function shotTracks() { root.tracks = [{ title: "Harry Hood", artist: "Phish" }, { title: "Tweezer", artist: "Phish" }, { title: "Ode to Joy", artist: "Beethoven" }]; }

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        spacing: 2
        model: root.tracks
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        header: PageHeader { title: "nugs Tracks"; subtitle: root.tracks.length > 0 ? Ui.countOf(root.tracks.length, "tracks") : "" }
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: list.width
            height: 60
            first: index === 0
            last: index === root.tracks.length - 1
            enabled: !!modelData.oid
            onClicked: Roon.trackAction(row.modelData.oid, "now")
            onContextRequested: (x, y) => { if (row.modelData.oid) root.trackMenu(String(row.modelData.oid), row.pointerAt(x, y)); }
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: row.modelData.title || ""; font.pixelSize: Ui.fontSizeLarge }
                StyledText { width: parent.width; visible: !!row.modelData.artist; text: row.modelData.artist || ""; color: Theme.onSurfaceVariant }
            }
        }
    }
    StyledText {
        anchors.centerIn: parent
        visible: root.tracks.length === 0
        text: "No tracks available"
        color: Theme.onSurfaceVariant
        font.pixelSize: Ui.fontSizeLarge
    }
}
