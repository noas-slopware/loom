import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's listening details (dialog_profile_listening_details, home.broo:1142): a span of the Recent
// listening calendar (a day, a week, or since a date). Header by its time span ("Since ..." / the date /
// "Week of ..."), the range, then the tabs "Genres", "Performers", "Albums" with the time listened and
// a bar against the span's longest. listeningDetails {first, last, tab} asks; listeningDetailsClear
// closes it.
DDialog {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openGenre(string name)
    readonly property var d: Roon.listeningDetails || ({})
    property string tab: "Genres"
    dialogWidth: 560
    heading: d.header || ""
    function show(first, last, tab) {
        root.tab = tab || "Genres";
        Roon.muse("listeningDetails", { first: first, last: last, tab: root.tab });
        open();
    }
    onClosed: Roon.muse("listeningDetailsClear", {})
    function hm(minutes) {
        const m = Math.round(minutes || 0);
        return m >= 60 ? Math.floor(m / 60) + "h " + (m % 60) + "m" : m + "m";
    }
    readonly property var rows: tab === "Performers" ? (d.performers || []) : tab === "Albums" ? (d.albums || []) : (d.genres || [])
    readonly property real maxMinutes: tab === "Performers" ? (d.maxPerformer || 1) : tab === "Albums" ? (d.maxAlbum || 1)
                                       : Math.max(1, ...((d.genres || []).map(g => g.minutes || 0)))

    StyledText { visible: !!root.d.range; text: root.d.range || ""; color: Theme.onSurfaceVariant }
    ConnectedButtonGroup {
        buttonHeight: Ui.buttonHeightXS
        value: root.tab
        options: [{ text: "Genres", value: "Genres" }, { text: "Performers", value: "Performers" }, { text: "Albums", value: "Albums" }]
        onSelected: v => root.tab = v
    }
    BusyIndicator { visible: !!root.d.loading; running: visible; anchors.horizontalCenter: parent.horizontalCenter }
    StyledText {
        visible: !root.d.loading && root.rows.length === 0
        color: Theme.onSurfaceVariant
    }
    Repeater {
        model: root.d.loading ? [] : root.rows
        delegate: ListRow {
            id: r
            required property var modelData
            required property int index
            readonly property bool person: root.tab === "Performers"
            readonly property bool genre: root.tab === "Genres"
            width: parent.width
            height: 64
            first: index === 0
            last: index === root.rows.length - 1
            menuKind: person ? "artist" : root.tab === "Albums" ? "album" : ""
            menuOid: modelData.oid || ""
            menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key || "", round: person })
            onClicked: {
                if (r.person) root.openArtist(modelData.key);
                else if (r.genre) root.openGenre(modelData.title || modelData.key);
                else root.openAlbum(modelData.key);
                root.close();
            }
            CoverArt {
                id: cov
                visible: !r.genre
                width: r.genre ? 0 : 48; height: 48
                anchors.verticalCenter: parent.verticalCenter
                imageKey: r.modelData.image || ""
                circle: r.person
                radius: Theme.radius("s")
                placeholderText: r.person ? Ui.initials(r.modelData.title) : ""
                requestSize: 96
            }
            Column {
                anchors.left: cov.right; anchors.leftMargin: r.genre ? 0 : Ui.spacingM
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Item {
                    width: parent.width; height: nm.height
                    StyledText { id: nm; width: parent.width - tm.width - Ui.spacingS; text: r.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                    StyledText { id: tm; anchors.right: parent.right; text: root.hm(r.modelData.minutes); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                }
                Rectangle {
                    width: parent.width; height: 6; radius: 3; color: Theme.secondaryContainer
                    Rectangle { width: parent.width * Math.min(1, (r.modelData.minutes || 0) / root.maxMinutes); height: parent.height; radius: 3; color: Theme.primary }
                }
            }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
