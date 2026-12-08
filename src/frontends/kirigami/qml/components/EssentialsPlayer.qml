import QtQuick
import QtMultimedia
import LoomKirigami

// Plays one Essentials clip (a plain https audio clip) locally, on this machine's own output: it is
// not a zone, so nothing in Roon changes. Created through a Loader by EssentialsDeck, which falls
// back to opening the album when Qt Multimedia is not installed.
Item {
    id: root
    property real volume: 1.0
    property bool mute: false
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property bool paused: player.playbackState === MediaPlayer.PausedState
    // The device is silent: its own mute or a volume of zero (Roon's "Your device is muted" overlay).
    readonly property bool muted: out.muted || out.volume === 0
    readonly property bool loading: player.mediaStatus === MediaPlayer.LoadingMedia || player.mediaStatus === MediaPlayer.BufferingMedia
        || (player.mediaStatus === MediaPlayer.NoMedia && player.source.toString() !== "" && player.error === MediaPlayer.NoError)
    readonly property bool failed: player.error !== MediaPlayer.NoError || player.mediaStatus === MediaPlayer.InvalidMedia
    property string error: player.errorString
    readonly property url current: player.source
    signal finished

    // Starts a clip from its beginning (the same clip again restarts it).
    function play(url) {
        player.stop();
        player.source = url;
        player.play();
    }
    function toggle() {
        if (playing)
            player.pause();
        else if (player.source.toString() !== "")
            player.play();
    }
    function stop() { player.stop(); }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput { id: out; volume: root.volume; muted: root.mute }
        onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia) root.finished()
    }
}
