import QtQuick
import Loom

NowPlayingPage {
    page: win.npPage
    topInset: topBar.height
    bar: player
    artHeld: win.reveal < 1
    flyScale: flight.grown
    flyTo: flight.shift
    queueRoom: win.compact ? 0 : queuePane.width > 0 ? queuePane.width + win.inset : 0
    onClose: win.closeNowPlaying()
    onOpenKaraoke: win.karaokeOpen = true
    onToggleQueue: player.showSide("queue")
    onOpenQueue: { win.sideTab = "queue"; win.queueOpen = true; }
    onPageChosen: p => win.npPage = p
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
    onViewParts: id => queuePartsDlg.openFor(id)
}
