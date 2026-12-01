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
    // Roon's waveform (docs: Waveform): {available, points: [0..255]}. With it the bar is the track's
    // waveform, the part left of the playhead in the progress colour; without it, the wavy line.
    property var waveform: null
    readonly property var wavePoints: waveform && waveform.available && waveform.points ? waveform.points : []
    readonly property bool hasWave: wavePoints.length > 0

    implicitHeight: hasWave ? 28 : 20
    implicitWidth: 300
    Accessible.role: Accessible.Slider
    Accessible.name: "Playback position"

    property real phase: 0
    property real amp: playing && _dragRatio < 0 ? 1.6 : 0
    Behavior on amp { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }

    component WaveCanvas: Canvas {
        id: wc
        property color barColor: "black"
        width: root.width
        height: root.height
        renderTarget: Canvas.FramebufferObject
        onBarColorChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections { target: root; function onWavePointsChanged() { wc.requestPaint(); } }
        // One bar per 3 px (2 + gap): the 2000 points are averaged down to what fits.
        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const pts = root.wavePoints;
            const n = Math.floor(width / 3);
            if (!pts.length || n < 1) return;
            ctx.fillStyle = barColor;
            for (let i = 0; i < n; i++) {
                const a = Math.floor(i * pts.length / n), b = Math.max(a + 1, Math.floor((i + 1) * pts.length / n));
                let sum = 0;
                for (let k = a; k < b; k++) sum += pts[k];
                const h = Math.max(2, (sum / (b - a)) / 255 * height);
                ctx.fillRect(i * 3, (height - h) / 2, 2, h);
            }
        }
    }
    WaveCanvas { visible: root.hasWave; barColor: Theme.withAlpha(Theme.onSurfaceVariant, 0.40) }
    Item {
        visible: root.hasWave
        width: root.ratio * root.width
        height: root.height
        clip: true
        WaveCanvas { barColor: Theme.primary }
    }
    Rectangle { visible: root.hasWave; x: Math.max(0, root.ratio * root.width - 1); width: 2; height: root.height; radius: 1; color: Theme.primary }

    ShaderEffect {
        visible: !root.hasWave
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
        running: !root.hasWave && (root.playing || root.amp > 0) && root.visible && (root.Window.window ? root.Window.window.visible : false)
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
