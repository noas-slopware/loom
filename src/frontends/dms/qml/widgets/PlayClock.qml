import QtQuick
import Loom
import qs.DCommon.Common

// Where playback is, for a progress bar that moves instead of jumping once a second: loomd tells whole seconds, and the
// lyrics' clock (Roon.lyrics.nowMs) runs on between them, past ticks that come late. It asks again each time the bar's end
// has a quarter of a pixel to go, and not at all while paused or out of sight. With reduced motion the seconds are enough.
Timer {
    id: root
    property bool active: true       // the bar is on screen
    property bool playing: false
    property real length: 0          // seconds
    property real travel: 0          // how far the bar's end goes over the whole track, in screen pixels
    property real position: 0        // seconds
    function sync() { position = Roon.lyrics.nowMs() / 1000; }
    repeat: true
    interval: travel > 0 ? Math.max(16, Math.min(1000, Math.round(length * 250 / travel))) : 1000
    running: active && playing && length > 0 && !Style.reduceMotion
    onTriggered: sync()
    onActiveChanged: if (active) sync()
    Component.onCompleted: sync()
    property var _told: Connections {
        target: Roon
        function onPositionChanged() { if (root.active) root.sync(); }
    }
}
