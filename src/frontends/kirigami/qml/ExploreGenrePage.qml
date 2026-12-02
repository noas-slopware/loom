import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// A genre box, view all (HM-57, component_view_all_explore_genre): a small all-caps header (the box's `header`), the genre
// as the title and the box's albums in a wrap grid with the release year over the first album of each year.
// navArgs: { genre, title?, header?, albums? }. Roon opens it from the album page's "More from <genre>" box, which passes
// the box's albums (album.moreFromGenre[].albums); without `albums` (Discover's genre rows, one featured album each) the
// page lists the Discover rows of that genre (`styles` and `styleDecades`). Without a genre the first genre box.
ViewAllPage {
    id: page
    readonly property var sh: (Roon.discover && Roon.discover.shelves) || ({})
    readonly property var boxRows: (sh.styles || []).concat(sh.styleDecades || [])
    readonly property string genre: navArgs && navArgs.genre ? String(navArgs.genre) : (boxRows.length > 0 ? String(boxRows[0].genre || "") : "")
    byYear: true
    kicker: navArgs && navArgs.header ? String(navArgs.header) : "Genre"
    heading: navArgs && navArgs.title ? String(navArgs.title) : genre
    albums: navArgs && navArgs.albums && navArgs.albums.length > 0 ? navArgs.albums : boxRows.filter(r => String(r.genre || "") === genre)
    function reload() { Roon.loadDiscover(); }
    Component.onCompleted: if (boxRows.length === 0) Roon.loadDiscover()
}
