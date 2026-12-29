import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// nugs: artists of a year (SV-43), a song's and a venue's shows (SV-45, SV-46).
NugsPage {
    mode: win.pageEntry.page === "nugsyear" ? "year" : win.pageEntry.page === "nugssong" ? "song" : "venue"
    args: win.pageEntry.args
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
}
