import QtQuick
import QtMultimedia
import Loom

// The Essentials clip player: Roon plays Drops on this device, not through a zone. Loaded by the deck
// through a Loader, so a system without Qt Multimedia only loses the sound (the deck says the drop
// couldn't play).
Item {
    id: root
    property url source
    property real volume: 0.8
    property bool muted: false
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property bool loading: player.mediaStatus === MediaPlayer.LoadingMedia || player.mediaStatus === MediaPlayer.BufferingMedia
    readonly property bool failed: player.error !== MediaPlayer.NoError
    function play() { if (!Qt.application.arguments.some(a => a === "--screenshot")) player.play(); }
    function pause() { player.pause(); }
    function stop() { player.stop(); }
    MediaPlayer {
        id: player
        source: root.source
        audioOutput: AudioOutput { volume: root.volume; muted: root.muted }
        onSourceChanged: root.play()
    }
}
