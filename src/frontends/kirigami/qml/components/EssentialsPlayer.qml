import QtQuick
import QtMultimedia

// Plays one Essentials clip (a plain https audio clip) locally, on this machine's own output: it is
// not a zone, so nothing in Roon changes. Created through a Loader by EssentialsStrip, which falls
// back to opening the item when Qt Multimedia is not installed.
Item {
    id: root
    property url clip
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property bool muted: out.muted || out.volume === 0
    property string error: player.errorString
    function toggle(url) {
        if (playing && String(player.source) === String(url)) {
            player.stop();
            return;
        }
        player.source = url;
        player.play();
    }
    function stop() { player.stop(); }
    readonly property url current: player.source
    MediaPlayer {
        id: player
        audioOutput: AudioOutput { id: out }
    }
}
