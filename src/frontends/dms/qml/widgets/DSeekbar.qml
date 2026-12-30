import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// The playing position, dux-music's slider look: the played part a wave while music plays, a handle, the rest a straight
// line. With Roon's waveform (docs: Waveform) the bar is the track's waveform, the part left of the playhead in the
// progress colour. Arrow keys step 5 seconds, Page Up / Down a tenth, Home goes to the start.
Item {
    id: root
    property real length: 0        // seconds
    property bool playing: false
    property bool shown: true      // false: covered, nothing moves
    property var waveform: null    // {available, points: [0..255]}
    readonly property var wavePoints: waveform && waveform.available && waveform.points ? waveform.points : []
    readonly property bool hasWave: wavePoints.length > 0
    signal seekRequested(real seconds)

    // Where the finger is, then where it asked to go until the zone's own position gets there.
    property real _dragRatio: -1
    property real _asked: -1
    readonly property real _own: length > 0 ? Math.max(0, Math.min(1, clock.position / length)) : 0
    PlayClock { id: clock; active: root.shown && root.visible && (root.Window.window?.visible ?? false); playing: root.playing; length: root.length; travel: root.width * Screen.devicePixelRatio }
    readonly property real ratio: _dragRatio >= 0 ? _dragRatio : _asked >= 0 ? _asked : _own
    on_OwnChanged: if (_asked >= 0 && Math.abs(_own - _asked) * length < 2.5) _asked = -1
    onLengthChanged: _asked = -1
    Timer { id: giveUp; interval: 1500; onTriggered: root._asked = -1 }
    function ask(seconds) {
        if (length <= 0) return;
        const s = Math.max(0, Math.min(length, seconds));
        _asked = s / length;
        giveUp.restart();
        seekRequested(Math.round(s));
    }

    implicitHeight: 28
    implicitWidth: 300
    activeFocusOnTab: length > 0
    Accessible.role: Accessible.Slider
    Accessible.name: "Playback position"
    Accessible.focusable: length > 0
    Accessible.onIncreaseAction: ask(ratio * length + 5)
    Accessible.onDecreaseAction: ask(ratio * length - 5)
    Keys.onPressed: ev => {
        if (length <= 0 || (ev.modifiers & ~Qt.KeypadModifier)) return;
        const at = ratio * length;
        switch (ev.key) {
        case Qt.Key_Left: ask(at - 5); break;
        case Qt.Key_Right: ask(at + 5); break;
        case Qt.Key_PageDown: ask(at - length / 10); break;
        case Qt.Key_PageUp: ask(at + length / 10); break;
        case Qt.Key_Home: ask(0); break;
        default: return;
        }
        ev.accepted = true;
    }
    FocusRing { visible: root.activeFocus; radius: Style.cornerRadiusXS + Style.focusRingOffset }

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
    WaveCanvas { visible: root.hasWave; barColor: Style.withAlpha(Style.onSurfaceVariant, 0.40) }
    Item {
        visible: root.hasWave
        width: root.ratio * root.width
        height: root.height
        clip: true
        WaveCanvas { barColor: Style.primary }
    }
    Rectangle { visible: root.hasWave; antialiasing: true; x: Math.max(0, root.ratio * root.width - 1); width: 2; height: root.height; radius: 1; color: Style.primary }

    M3WaveProgress {
        anchors.fill: parent
        visible: !root.hasWave && root.length > 0
        value: root.ratio
        lineWidth: 4
        amp: 3
        wavelength: 40
        phaseSpeed: -Math.PI * 2 / 1.6
        isPlaying: root.shown && root.playing && root._dragRatio < 0
        fillColor: Style.primary
        trackColor: Style.withAlpha(Style.primary, 0.28)
        roundEnds: true
        showPlayhead: false
        showHandle: true
        handleColor: Style.primary
        handleWidth: mouse.pressed ? Style.sliderHandleWidthPressed : Style.sliderHandleWidth
        handleHeight: root.height
        handleGap: Style.sliderHandleGap
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.topMargin: -8
        anchors.bottomMargin: -8
        enabled: root.length > 0
        cursorShape: Qt.PointingHandCursor
        function ratioAt(x) { return Math.max(0, Math.min(1, x / root.width)); }
        onPressed: e => root._dragRatio = ratioAt(e.x)
        onPositionChanged: e => { if (pressed) root._dragRatio = ratioAt(e.x); }
        onReleased: { const r = root._dragRatio; root._dragRatio = -1; root.ask(r * root.length); }
        onCanceled: root._dragRatio = -1
    }
}
