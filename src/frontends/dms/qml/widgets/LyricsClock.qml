import QtQuick
import Loom
import "LyricsModel.js" as LyricsModel

// Where playback is in Roon.lyrics, for the lyrics view and the karaoke view: the line groups, the one being sung, and
// the one moving in early. Its only timer is a single-shot for the next line's lead-in, while playing and `active`.
// Adapted from Dux Modular Shell (MIT): Services/LyricsController.qml.
Item {
    id: root
    property bool active: true
    // The share of its move a line is on its way before it starts.
    property real leadShare: LyricsModel.lineLeadIn
    readonly property var lyrics: Roon.lyrics
    readonly property bool synced: lyrics.synced
    readonly property bool playing: lyrics.playing
    visible: false
    function currentTime() { return lyrics.nowMs() / 1000; }
    onActiveChanged: resync()
    Component.onCompleted: rebuild()

    property var lines: []
    property var items: []
    property real sampleTime: -1
    property int followIndex: -1
    // True while a seek moves the clock, so a row can tell a jump from playback.
    property bool jumping: false
    readonly property bool canSeekLines: synced
    function rebuild() {
        lines = synced ? LyricsModel.prepare(lyrics.lines, Number(Roon.nowPlaying.length) || 0) : [];
        items = LyricsModel.buildItems(lines, LyricsModel.breakGap);
        resync();
    }
    function resync() {
        leadIn.stop();
        // Out of sight nothing is armed: coming back resyncs it.
        if (!active)
            return;
        if (!synced || lines.length === 0) {
            sampleTime = -1;
            followIndex = -1;
            return;
        }
        const at = lyrics.nowMs() / 1000;
        const idx = LyricsModel.indexFor(at, lines);
        // Back in time, or more than one line on: a seek.
        const was = LyricsModel.indexFor(sampleTime, lines);
        jumping = at < sampleTime - 0.05 || Math.abs(idx - was) > 1;
        const upcoming = lines[idx + 1];
        const leadInAt = upcoming ? upcoming.t - upcoming.move * leadShare : Infinity;
        sampleTime = at;
        followIndex = at >= leadInAt ? idx + 1 : idx;
        jumping = false;
        if (playing && Number.isFinite(leadInAt) && leadInAt > at) {
            leadIn.interval = Math.max(1, Math.round((leadInAt - at) * 1000));
            leadIn.start();
        }
    }
    function seekToTime(t) {
        if (!canSeekLines || !Number.isFinite(t))
            return;
        Roon.seekMs(Math.max(0, Math.round(t * 1000)));
    }
    Timer { id: leadIn; onTriggered: root.resync() }
    Connections {
        target: root.lyrics
        function onChanged() { root.rebuild(); }
        // Line and word starts, play / pause, seeks.
        function onCurrentChanged() { root.resync(); }
    }
}
