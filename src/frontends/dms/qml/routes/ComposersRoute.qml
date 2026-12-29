import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's composer browser: classical composers by default, "Show all composers" switches (remembered).
ArtistsPage {
    readonly property bool classical: Roon.composersClassicalOnly
    artists: Roon.library("composers")
    title: classical ? "My Classical Composers" : "My Composers"
    noun: "composers"
    sortPage: "composers"
    browserPage: "composers"
    countText: classical && Roon.composerCounts.all !== undefined
        ? artists.count + " of " + Roon.composerCounts.all + " composers" : artists.count + " composers"
    toggleText: classical ? "Show all composers" : "Show only classical composers"
    emptyText: classical ? "You don't have any classical composers" : "You don't have any composers in your library"
    onToggled: Roon.composersClassicalOnly = !classical
    onOpenArtist: key => win.openArtist(key)
}
