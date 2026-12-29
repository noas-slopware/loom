import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ArtistsPage {
    readonly property string genreName: win.pageEntry.args.name || ""
    property bool shown: false
    onGenreNameChanged: if (shown) Roon.loadGenreArtists(genreName)
    Component.onCompleted: { shown = true; Roon.loadGenreArtists(genreName); }
    readonly property bool linked: Roon.internalLink === "connected"
    onLinkedChanged: if (shown && linked) Roon.loadGenreArtists(genreName)
    artists: Roon.library("genreArtists"); title: genreName; sortPage: ""; onOpenArtist: key => win.openArtist(key)
}
