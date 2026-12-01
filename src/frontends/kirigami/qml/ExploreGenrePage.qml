import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Discover's genre box, view all (HM-57): a small all-caps header ("Genre"), the genre as the title and the box's
// albums in a wrap grid with the release year over the first album of each year. navArgs: { genre, title?, header? };
// the albums are the Discover rows of that genre (loomd's genre boxes: `styles` and `styleDecades`, each row an
// album with its genre). Without a genre the first genre box.
ViewAllPage {
    id: page
    readonly property var sh: (Roon.discover && Roon.discover.shelves) || ({})
    readonly property var boxRows: (sh.styles || []).concat(sh.styleDecades || [])
    readonly property string genre: navArgs && navArgs.genre ? String(navArgs.genre) : (boxRows.length > 0 ? String(boxRows[0].genre || "") : "")
    byYear: true
    kicker: navArgs && navArgs.header ? String(navArgs.header) : "Genre"
    heading: navArgs && navArgs.title ? String(navArgs.title) : genre
    albums: boxRows.filter(r => String(r.genre || "") === genre)
    function reload() { Roon.loadDiscover(); }
    Component.onCompleted: if (boxRows.length === 0) Roon.loadDiscover()
}
