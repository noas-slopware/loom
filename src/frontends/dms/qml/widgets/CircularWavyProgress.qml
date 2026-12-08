import QtQuick
import Loom

// M3 circular wavy progress (determinate): a wavy arc for the progress and a flat track after a gap.
// The lyrics view draws an instrumental break with it.
// Adapted from Dux Modular Shell (MIT): DCommon/Widgets/DCircularWavyProgress.qml (the determinate part; the
// indeterminate spin and the limit marker are left out, nothing here uses them).
Item {
    id: root

    property real progress: 0
    property color color: Theme.primary
    property color trackColor: Theme.secondaryContainer
    property real strokeWidth: 4
    property real trackStrokeWidth: 4
    property real gapSize: 4
    property real wavelength: 15
    // Pixels per second the wave travels; 0 holds it still (nothing animates while paused).
    property real waveSpeed: wavelength
    property real maxWaveAmplitude: 1.6
    property real startAngle: -90
    property bool animationsEnabled: !Theme.reduceMotion

    property real currentAmplitude: 0
    property real waveOffset: 0

    readonly property real clampedProgress: {
        const v = Number(progress);
        return isNaN(v) ? 0 : Math.max(0, Math.min(1, v));
    }
    // Flat at both ends, wavy in between.
    readonly property real targetAmplitude: clampedProgress <= 0.1 || clampedProgress >= 0.95 ? 0 : 1
    readonly property int waveCount: {
        const r = Math.min(width, height) / 2 - strokeWidth / 2;
        return (wavelength > 0 && r > 0) ? Math.max(5, Math.round(2 * Math.PI * r / wavelength)) : 5;
    }
    readonly property bool waveAnimating: visible && currentAmplitude > 0 && waveSpeed > 0 && wavelength > 0 && width > 0 && height > 0
    readonly property real fullTurn: 2 * Math.PI
    readonly property real ringRadius: Math.max(0, (Math.min(width, height) - strokeWidth) / 2)
    readonly property real sweepAngle: clampedProgress * fullTurn
    // Pixels cleared between the progress arc and the track (gap + both round-cap insets).
    readonly property real trackClearance: {
        if (sweepAngle <= 0)
            return 0;
        const arcLength = sweepAngle * ringRadius;
        return 2 * Math.min(arcLength, strokeWidth / 2) + Math.min(arcLength, gapSize);
    }
    readonly property real trackStartAngle: sweepAngle + (ringRadius > 0 ? trackClearance / ringRadius : 0)
    readonly property real tailAngle: fullTurn - (ringRadius > 0 ? trackClearance / ringRadius : 0)

    implicitWidth: 48
    implicitHeight: 48
    Component.onCompleted: currentAmplitude = targetAmplitude
    onTargetAmplitudeChanged: {
        amplitudeAnim.stop();
        if (!animationsEnabled) {
            currentAmplitude = targetAmplitude;
            return;
        }
        amplitudeAnim.from = currentAmplitude;
        amplitudeAnim.to = targetAmplitude;
        amplitudeAnim.easing.bezierCurve = targetAmplitude > currentAmplitude ? Ui.curveSlowEffects : Ui.curveFastEffects;
        amplitudeAnim.start();
    }

    NumberAnimation {
        id: amplitudeAnim
        target: root
        property: "currentAmplitude"
        duration: 500
        easing.type: Easing.BezierSpline
    }

    NumberAnimation {
        target: root
        property: "waveOffset"
        from: 0
        to: 1
        loops: Animation.Infinite
        running: root.waveAnimating && root.animationsEnabled
        duration: Math.max(50, Math.round(root.wavelength / Math.max(root.waveSpeed, 0.0001) * 1000 * root.waveCount))
    }

    ShaderEffect {
        property real widthPx: root.width
        property real heightPx: root.height
        property real radiusPx: root.ringRadius
        property real waveCount: root.waveCount
        property real ampPx: root.currentAmplitude * root.maxWaveAmplitude
        property real phase: (root.currentAmplitude > 0 && root.waveSpeed > 0) ? root.fullTurn * root.waveCount * root.waveOffset : 0
        property real theta0: root.startAngle * Math.PI / 180
        property real sweep: root.sweepAngle
        property real trackStart: root.trackStartAngle
        property real trackStop: root.tailAngle
        property real lineWidthPx: root.strokeWidth
        property real trackWidthPx: root.trackStrokeWidth
        property real showTrack: (root.trackColor.a > 0 && root.tailAngle > root.trackStartAngle) ? 1 : 0
        property real showProgress: (root.color.a > 0 && root.sweepAngle > 0) ? 1 : 0
        property vector4d fillColor: Qt.vector4d(root.color.r, root.color.g, root.color.b, root.color.a)
        property vector4d trackColor: Qt.vector4d(root.trackColor.r, root.trackColor.g, root.trackColor.b, root.trackColor.a)
        property real pastStart: 0
        property real pastStop: 0
        property real showPast: 0
        property real dimOpacity: 0.5
        property real markerAngle: 0
        property real markerOn: 0
        property real markerReachPx: root.strokeWidth * 1.5

        anchors.fill: parent
        visible: root.ringRadius > 0
        fragmentShader: "qrc:/loom/shaders/circular_wavy_progress.frag.qsb"
        blending: true
    }
}
