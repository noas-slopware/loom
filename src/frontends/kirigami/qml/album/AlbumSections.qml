import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's one-box sections under the track list: more from the artist (with the "Discography" button), recommended albums,
// similar albums, more from collaborators, similar performers, "Explore" + genre + years, and for nugs shows "More shows
// from <artist>" (tabs "Latest" / "Popular") and the nugs fans' picks.
ColumnLayout {
    id: root
    property var album: ({})
    readonly property var a: album || ({})
    property string showsTab: "latest"
    spacing: Kirigami.Units.largeSpacing

    component AlbumShelf: Shelf {
        id: shelf
        property var rows: []
        Layout.fillWidth: true
        model: rows
        itemHeight: itemWidth + Kirigami.Units.gridUnit * 4.5
        delegate: AlbumCell {
            required property var modelData
            width: shelf.itemWidth
            height: shelf.itemHeight
            imageKey: modelData.image || ""
            title: modelData.title || ""
            subtitle: modelData.artist || ""
            detail: modelData.format || ""
            compilation: !!modelData.compilation
            rating: modelData.rating === undefined ? -1 : modelData.rating
            isPick: !!modelData.isPick
            playable: true
            menuKind: "album"
            menuOid: modelData.oid || ""
            menuKey: modelData.key
            onClicked: Router.go("album", modelData.key)
            onPlayClicked: Roon.playAlbum(modelData.key, "now")
        }
    }

    AlbumShelf {
        title: "More from " + (root.a.artist || "this artist") + " in your library"
        rows: (root.a.moreFromArtist || []).filter(x => x.key !== root.a.key)
        Controls.Button {
            visible: !!(root.a.artists || [])[0]
            text: "Discography"
            onClicked: Router.go("artist", root.a.artists[0].key)
        }
    }
    AlbumShelf { title: "Recommended for you"; rows: root.a.recommended || [] }
    AlbumShelf { title: "Similar albums"; rows: root.a.similar || [] }
    AlbumShelf {
        title: "More from collaborators"
        rows: root.a.moreFromCollaborators ? root.a.moreFromCollaborators.albums || [] : []
        showMore: true
        onMore: Router.window.openArtistViewAll("albumCollaborators")
    }
    PeopleCarousel { Layout.fillWidth: true; title: "Similar performers"; rows: root.a.similarPerformers || [] }
    Repeater {
        model: root.a.moreFromGenre || []
        delegate: AlbumShelf {
            required property var modelData
            title: modelData.header + " " + modelData.title + (modelData.subheader ? " " + modelData.subheader : "")
            rows: modelData.albums || []
            Controls.Button {
                text: modelData.title
                onClicked: Router.go("genre", modelData.genre || modelData.title)
            }
        }
    }
    // nugs shows: "More shows from <artist>" with its Latest / Popular tabs, and what nugs fans also listened to.
    AlbumShelf {
        title: root.a.nugsLiveShows ? root.a.nugsLiveShows.title : ""
        rows: root.a.nugsLiveShows ? (root.showsTab === "popular" ? root.a.nugsLiveShows.popular : root.a.nugsLiveShows.latest) || [] : []
        PageTabs {
            visible: !!root.a.nugsLiveShows
            currentId: root.showsTab
            tabs: [{ id: "latest", label: "Latest" }, { id: "popular", label: "Popular" }]
            onSelected: id => root.showsTab = id
        }
    }
    AlbumShelf { title: "Fans also listened to"; rows: root.a.nugsFansAlsoListenedTo ? root.a.nugsFansAlsoListenedTo.albums || [] : [] }
}
