import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EqMath.js" as EqMath

// The frequency response of a parametric EQ (Roon's EQ canvas): a log frequency axis, dB grid, the
// summed response and one draggable dot per band (x = frequency, y = gain). A drag only previews
// (bandDragged); bandReleased is the one place the caller sends the spec.
Item {
    id: root
    property var bands: []
    property real preGain: 0
    property real range: 12            // the graph shows -range .. +range dB
    property int selected: -1
    signal bandSelected(int index)
    signal bandDragged(int index, real frequency, real gain)
    signal bandReleased(int index)

    readonly property var bandColors: ["#E02954", "#E6BB72", "#57C6B9", "#5D9CE1", "#9D88EE", "#F08A4B", "#6FBF63", "#D56DB0"]
    readonly property real padL: Kirigami.Units.gridUnit * 2.4
    readonly property real padB: Kirigami.Units.gridUnit * 1.3
    readonly property real padT: Kirigami.Units.smallSpacing * 2
    readonly property real padR: Kirigami.Units.smallSpacing * 2
    readonly property real plotW: width - padL - padR
    readonly property real plotH: height - padT - padB
    readonly property real logSpan: Math.log(EqMath.MAX_F / EqMath.MIN_F)
    implicitHeight: Kirigami.Units.gridUnit * 14

    function xFor(f) { return padL + plotW * Math.log(f / EqMath.MIN_F) / logSpan; }
    function fFor(x) { return EqMath.MIN_F * Math.exp(Math.max(0, Math.min(1, (x - padL) / plotW)) * logSpan); }
    function yFor(db) { return padT + plotH * (range - db) / (2 * range); }
    function dbFor(y) { return range - (y - padT) / plotH * 2 * range; }
    function dotDb(b) {
        const t = EqMath.typeInfo(b.type);
        return t.gain ? Number(b.gainDb) || 0 : EqMath.bandDb(b, b.frequency) + root.preGain * 0;
    }

    onBandsChanged: canvas.requestPaint()
    onPreGainChanged: canvas.requestPaint()
    onRangeChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    Connections { target: Kirigami.Theme; function onTextColorChanged() { canvas.requestPaint(); } }

    Canvas {
        id: canvas
        anchors.fill: parent
        renderTarget: Canvas.Image
        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const tc = Kirigami.Theme.textColor, hc = Kirigami.Theme.linkColor;
            const rgba = (c, a) => "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + "," + a + ")";
            ctx.font = Math.round(Kirigami.Units.gridUnit * 0.7) + "px sans-serif";
            ctx.textBaseline = "middle";
            // dB grid
            const step = root.range <= 6 ? 3 : root.range <= 12 ? 6 : root.range <= 24 ? 12 : 24;
            for (let db = -Math.floor(root.range / step) * step; db <= root.range + 1e-6; db += step) {
                const y = root.yFor(db);
                ctx.strokeStyle = rgba(tc, db === 0 ? 0.45 : 0.14);
                ctx.lineWidth = db === 0 ? 1.5 : 1;
                ctx.beginPath(); ctx.moveTo(root.padL, y); ctx.lineTo(root.padL + root.plotW, y); ctx.stroke();
                ctx.fillStyle = rgba(tc, 0.6);
                ctx.textAlign = "right";
                ctx.fillText((db > 0 ? "+" : "") + db, root.padL - 6, y);
            }
            // frequency grid
            const fs = [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000];
            ctx.textAlign = "center";
            for (const f of fs) {
                const x = root.xFor(f);
                ctx.strokeStyle = rgba(tc, 0.14);
                ctx.lineWidth = 1;
                ctx.beginPath(); ctx.moveTo(x, root.padT); ctx.lineTo(x, root.padT + root.plotH); ctx.stroke();
                ctx.fillStyle = rgba(tc, 0.6);
                ctx.fillText(f >= 1000 ? (f / 1000) + "k" : String(f), x, root.padT + root.plotH + root.padB * 0.55);
            }
            // response
            const n = Math.max(40, Math.round(root.plotW / 3));
            ctx.beginPath();
            for (let i = 0; i <= n; i++) {
                const f = EqMath.MIN_F * Math.exp(root.logSpan * i / n);
                const db = Math.max(-root.range, Math.min(root.range, EqMath.totalDb(root.bands, root.preGain, f)));
                const x = root.xFor(f), y = root.yFor(db);
                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
            }
            ctx.strokeStyle = rgba(hc, 1);
            ctx.lineWidth = 2.5;
            ctx.lineJoin = "round";
            ctx.stroke();
        }
    }

    Repeater {
        model: root.bands
        delegate: Rectangle {
            required property var modelData
            required property int index
            readonly property bool sel: root.selected === index
            readonly property real d: Kirigami.Units.gridUnit * (sel ? 1.15 : 0.95)
            width: d
            height: d
            radius: d / 2
            x: root.xFor(Math.max(EqMath.MIN_F, Math.min(EqMath.MAX_F, Number(modelData.frequency) || 1000))) - d / 2
            y: root.yFor(Math.max(-root.range, Math.min(root.range, root.dotDb(modelData)))) - d / 2
            color: modelData.enabled ? root.bandColors[index % root.bandColors.length] : "transparent"
            border.width: sel ? 3 : 2
            border.color: sel ? Kirigami.Theme.textColor : root.bandColors[index % root.bandColors.length]
            opacity: modelData.enabled ? 1 : 0.7
            Controls.Label {
                anchors.centerIn: parent
                text: parent.index + 1
                font.pixelSize: parent.d * 0.55
                font.weight: Font.DemiBold
                color: parent.modelData.enabled ? "white" : Kirigami.Theme.textColor
            }
        }
    }

    MouseArea {
        id: drag
        anchors.fill: parent
        property int active: -1
        function nearest(mx, my) {
            let best = -1, bd = Math.pow(Kirigami.Units.gridUnit * 1.6, 2);
            for (let i = 0; i < root.bands.length; i++) {
                const b = root.bands[i];
                const dx = root.xFor(Number(b.frequency) || 1000) - mx, dy = root.yFor(root.dotDb(b)) - my;
                const d2 = dx * dx + dy * dy;
                if (d2 < bd) { bd = d2; best = i; }
            }
            return best;
        }
        onPressed: mouse => {
            active = nearest(mouse.x, mouse.y);
            if (active >= 0) root.bandSelected(active);
        }
        onPositionChanged: mouse => {
            if (active < 0) return;
            const b = root.bands[active];
            const t = EqMath.typeInfo(b.type);
            const f = EqMath.clamp(root.fFor(mouse.x), EqMath.MIN_F, EqMath.MAX_F);
            const g = t.gain ? EqMath.clamp(Math.round(root.dbFor(mouse.y) * 10) / 10, EqMath.MIN_G, EqMath.MAX_G) : (Number(b.gainDb) || 0);
            root.bandDragged(active, Math.round(f * 10) / 10, g);
        }
        onReleased: { if (active >= 0) root.bandReleased(active); active = -1; }
        onCanceled: active = -1
    }
}
