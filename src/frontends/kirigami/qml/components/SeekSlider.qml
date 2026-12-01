import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// The seek bar: Roon's waveform (prop waveform, 2000 display points 0..255, one bar per few pixels,
// the part left of the position in the highlight colour) when the Core has analysed the track, a
// plain groove otherwise. It is a Slider, so keyboard, touch and the seek-on-release callers of the
// old slider keep working unchanged.
Controls.Slider {
    id: root
    readonly property var points: (Roon.waveform && Roon.waveform.available && Roon.waveform.points) ? Roon.waveform.points : []
    readonly property bool wave: points.length > 0
    readonly property real fraction: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0

    implicitHeight: wave ? Kirigami.Units.gridUnit * 2.2 : Kirigami.Units.gridUnit * 1.4

    background: Item {
        x: root.leftPadding
        y: root.topPadding
        width: root.availableWidth
        height: root.availableHeight

        // Plain groove (no waveform yet).
        Rectangle {
            visible: !root.wave
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: Kirigami.Units.smallSpacing
            radius: height / 2
            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
            Rectangle {
                width: parent.width * root.fraction
                height: parent.height
                radius: parent.radius
                color: Kirigami.Theme.highlightColor
            }
        }

        // Waveform: drawn once per size / track, the progress is a clip over a second copy.
        Canvas {
            id: base
            visible: root.wave
            anchors.fill: parent
            property color barColor: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.28)
            onBarColorChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            Connections { target: root; function onPointsChanged() { base.requestPaint(); hi.requestPaint(); } }
            onPaint: root.paintBars(getContext("2d"), width, height, barColor)
        }
        Item {
            visible: root.wave
            width: parent.width * root.fraction
            height: parent.height
            clip: true
            Canvas {
                id: hi
                width: root.availableWidth
                height: parent.height
                property color barColor: Kirigami.Theme.highlightColor
                onBarColorChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: root.paintBars(getContext("2d"), width, height, barColor)
            }
        }
    }
    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + (root.availableHeight - height) / 2
        implicitWidth: root.wave ? 3 : Kirigami.Units.gridUnit
        implicitHeight: root.wave ? root.availableHeight : Kirigami.Units.gridUnit
        width: implicitWidth
        height: implicitHeight
        radius: width / 2
        color: root.pressed ? Qt.lighter(Kirigami.Theme.highlightColor, 1.2) : Kirigami.Theme.highlightColor
        visible: root.wave || root.enabled
    }

    // One bar per (bar + gap) pixels; its height is the mean of the points it covers, at least a minimum.
    function paintBars(ctx, w, h, color) {
        ctx.reset();
        const pts = root.points, n = pts.length;
        if (n === 0 || w <= 0)
            return;
        const barW = Math.max(2, Math.round(Kirigami.Units.smallSpacing / 2)), gap = Math.max(1, Math.round(barW / 2));
        const bars = Math.max(1, Math.floor(w / (barW + gap)));
        ctx.fillStyle = color;
        for (let i = 0; i < bars; i++) {
            const a = Math.floor(i * n / bars), b = Math.max(a + 1, Math.floor((i + 1) * n / bars));
            let sum = 0;
            for (let j = a; j < b; j++)
                sum += pts[j];
            const amp = sum / (b - a) / 255;
            const bh = Math.max(Kirigami.Units.smallSpacing, amp * h);
            ctx.fillRect(i * (barW + gap), (h - bh) / 2, barW, bh);
        }
    }
}
