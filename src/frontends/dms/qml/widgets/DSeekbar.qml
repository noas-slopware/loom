import QtQuick
import Loom

// Playback position like DMS's media seekbar (Widgets/DSeekbar.qml): a thin line,
// wavy while playing (M3 wavy progress via DMS's wave_progress shader), flat when
// paused, with a playhead. The wave only animates while playing and visible.
Item {
    id: root
    property real position: 0      // seconds
    property real length: 0        // seconds
    property bool playing: false
    property real _dragRatio: -1
    readonly property real ratio: _dragRatio >= 0 ? _dragRatio : length > 0 ? Math.max(0, Math.min(1, position / length)) : 0
    signal seekRequested(real seconds)

    implicitHeight: 20
    implicitWidth: 300
    Accessible.role: Accessible.Slider
    Accessible.name: "Playback position"

    property real phase: 0
    property real amp: playing && _dragRatio < 0 ? 1.6 : 0
    Behavior on amp { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }

    ShaderEffect {
        anchors.fill: parent
        blending: true
        readonly property real widthPx: width
        readonly property real heightPx: height
        readonly property real value: root.ratio
        readonly property real actualValue: root.ratio
        readonly property real phase: root.phase
        readonly property real ampPx: root.amp
        readonly property real wavelengthPx: 20
        readonly property real lineWidthPx: 2
        readonly property real showActual: 0
        readonly property color fillColor: Theme.primary
        readonly property color trackColor: Theme.withAlpha(Theme.surfaceVariant, 0.40)
        readonly property color playheadColor: Theme.primary
        readonly property color actualColor: Theme.withAlpha(Theme.onSurface, 0.38)
        fragmentShader: "qrc:/loom/shaders/wave_progress.frag.qsb"
    }
    FrameAnimation {
        running: (root.playing || root.amp > 0) && root.visible && (root.Window.window ? root.Window.window.visible : false)
        onTriggered: root.phase = (root.phase + 0.03 * frameTime * 60) % 6.28318530718
    }
    MouseArea {
        anchors.fill: parent
        anchors.topMargin: -8
        anchors.bottomMargin: -8
        enabled: root.length > 0
        cursorShape: Qt.PointingHandCursor
        function ratioAt(x) { return Math.max(0, Math.min(1, x / root.width)); }
        onPressed: e => root._dragRatio = ratioAt(e.x)
        onPositionChanged: e => { if (pressed) root._dragRatio = ratioAt(e.x); }
        onReleased: {
            root.seekRequested(Math.round(root._dragRatio * root.length));
            root._dragRatio = -1;
        }
        onCanceled: root._dragRatio = -1
    }
}
