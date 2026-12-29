import QtQuick
import Loom
import "../shell/muse/EqMath.js" as EqMath
import qs.DCommon.Common

// The response of ARC's equalizer: a log frequency axis, a dB grid, the summed curve and a dot per band. A drag only previews
// (bandDragged); bandReleased is where the page sends the bands.
Rectangle {
    id: root
    property var bands: []             // ArcFmt.graphBands()
    property real preGain: 0
    property real range: 24            // -range .. +range dB
    property int selected: -1
    property bool editable: true
    signal bandSelected(int index)
    signal bandDragged(int index, real frequency, real gain)
    signal bandReleased(int index)

    readonly property var bandColors: ["#E02954", "#E6BB72", "#57C6B9", "#5D9CE1", "#9D88EE", "#E78FB3", "#7FB069", "#F29E4C", "#4DB6E5", "#C47ED9"]
    readonly property real padL: 44
    readonly property real padR: 14
    readonly property real padT: 14
    readonly property real padB: 26
    readonly property real plotW: width - padL - padR
    readonly property real plotH: height - padT - padB
    readonly property real logSpan: Math.log(EqMath.MAX_F / EqMath.MIN_F)
    implicitHeight: 240
    color: Style.hostChipSurface

    function fx(f) { return padL + plotW * Math.log(Math.max(EqMath.MIN_F, f) / EqMath.MIN_F) / logSpan; }
    function xf(x) { return EqMath.MIN_F * Math.exp(Math.max(0, Math.min(1, (x - padL) / plotW)) * logSpan); }
    function gy(db) { return padT + plotH * (range - db) / (2 * range); }
    function yg(y) { return range - (y - padT) / plotH * 2 * range; }
    function dotDb(b) { return EqMath.typeInfo(b.type).gain ? Number(b.gainDb) || 0 : EqMath.bandDb(b, b.frequency); }

    onBandsChanged: cv.requestPaint()
    onPreGainChanged: cv.requestPaint()
    Connections { target: Theme; function onPaletteChanged() { cv.requestPaint(); } }

    Canvas {
        id: cv
        anchors.fill: parent
        renderTarget: Canvas.Image
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            ctx.font = "11px sans-serif";
            ctx.textBaseline = "middle";
            ctx.textAlign = "right";
            ctx.lineWidth = 1;
            const step = root.range > 18 ? 12 : 6;
            for (let d = -Math.floor(root.range / step) * step; d <= root.range; d += step) {
                const y = Math.round(root.gy(d)) + 0.5;
                ctx.strokeStyle = d === 0 ? Qt.rgba(0.5, 0.5, 0.5, 0.55) : Qt.rgba(0.5, 0.5, 0.5, 0.2);
                ctx.beginPath(); ctx.moveTo(root.padL, y); ctx.lineTo(root.padL + root.plotW, y); ctx.stroke();
                ctx.fillStyle = Style.onSurfaceVariant;
                ctx.fillText(String(d), root.padL - 6, y);
            }
            ctx.textAlign = "center";
            ctx.textBaseline = "alphabetic";
            for (const f of [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000]) {
                const x = Math.round(root.fx(f)) + 0.5;
                ctx.strokeStyle = Qt.rgba(0.5, 0.5, 0.5, 0.2);
                ctx.beginPath(); ctx.moveTo(x, root.padT); ctx.lineTo(x, root.padT + root.plotH); ctx.stroke();
                ctx.fillStyle = Style.onSurfaceVariant;
                ctx.fillText(f >= 1000 ? (f / 1000) + "k" : String(f), x, root.height - 8);
            }
            ctx.beginPath(); ctx.rect(root.padL, root.padT, root.plotW, root.plotH); ctx.clip();
            ctx.lineWidth = 2.5;
            ctx.lineJoin = "round";
            ctx.strokeStyle = Style.primary;
            ctx.beginPath();
            const n = 160;
            for (let i = 0; i <= n; i++) {
                const f = EqMath.MIN_F * Math.exp(i / n * root.logSpan);
                const x = root.fx(f), y = root.gy(EqMath.totalDb(root.bands, root.preGain, f));
                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
            }
            ctx.stroke();
        }
    }
    Repeater {
        model: root.editable ? root.bands.length : 0
        delegate: Rectangle {
            id: dot
            required property int index
            readonly property var b: root.bands[index] || ({})
            readonly property bool sel: root.selected === index
            readonly property color tint: root.bandColors[index % root.bandColors.length]
            width: sel ? 24 : 20
            height: width
            radius: width / 2
            x: root.fx(Math.min(EqMath.MAX_F, Number(b.frequency) || 1000)) - width / 2
            y: root.gy(Math.max(-root.range, Math.min(root.range, root.dotDb(b)))) - height / 2
            color: b.enabled ? tint : Style.hostChipSurface
            border.width: sel ? 3 : 2
            border.color: sel ? Style.onSurface : tint
            LineText { anchors.centerIn: parent; text: dot.index + 1; font.pixelSize: 11; font.weight: Style.fontWeightBold; color: dot.b.enabled ? "white" : Style.onSurface }
        }
    }
    MouseArea {
        anchors.fill: parent
        enabled: root.editable
        preventStealing: active >= 0
        property int active: -1
        function nearest(mx, my) {
            let best = -1, near = 26 * 26;
            for (let i = 0; i < root.bands.length; i++) {
                const dx = root.fx(Number(root.bands[i].frequency) || 1000) - mx, dy = root.gy(root.dotDb(root.bands[i])) - my;
                if (dx * dx + dy * dy < near) { near = dx * dx + dy * dy; best = i; }
            }
            return best;
        }
        onPressed: e => { active = nearest(e.x, e.y); if (active >= 0) root.bandSelected(active); else e.accepted = false; }
        onPositionChanged: e => {
            if (active < 0) return;
            const b = root.bands[active];
            const g = EqMath.typeInfo(b.type).gain ? EqMath.clamp(Math.round(root.yg(e.y) * 10) / 10, EqMath.MIN_G, EqMath.MAX_G) : Number(b.gainDb) || 0;
            root.bandDragged(active, EqMath.clamp(root.xf(e.x), EqMath.MIN_F, EqMath.MAX_F), g);
        }
        onReleased: { if (active >= 0) root.bandReleased(active); active = -1; }
        onCanceled: { if (active >= 0) root.bandReleased(active); active = -1; }
    }
}
