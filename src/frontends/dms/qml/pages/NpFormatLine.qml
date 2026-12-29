import QtQuick
import Loom
import qs.DCommon.Common

// Now Playing's quality line: the signal path's light with its label (`signalShown`), and with `showFormat` Roon's format
// line (settings.nowplaying_format): the service mark for a streaming
// track, then labels for the format, sample rate, bit depth (lossless), channels, MQA
// rate, bitrate (lossy) and a red CORRUPT; under it "Dynamic range" with its LU value, which opens
// Roon's explanation (menu_loudness_info). `file` is nowPlayingFile.file; `fallback` the album's format.
Column {
    id: root
    property var file: ({})
    property string source: ""
    property string fallback: ""
    property bool showFormat: true
    property bool signalShown: false
    readonly property Item signalLight: light
    signal openSignalPath
    spacing: Style.spacingXS
    function rate(hz) {
        if (!hz) return "";
        const k = hz / 1000;
        return (Math.round(k * 10) / 10) + "kHz";
    }
    readonly property var labels: {
        const f = file || {};
        const out = [];
        if (f.format || f.formatText) out.push(f.format || f.formatText);
        if (f.sampleRate) out.push(rate(f.sampleRate));
        if (f.bitsPerSample && f.lossless !== false) out.push(f.bitsPerSample + "bit");
        if (f.channels) out.push(f.channels + "ch");
        if (f.mqaSampleRate) out.push("MQA " + rate(f.mqaSampleRate));
        if (f.bitrate && f.lossless === false) out.push(f.bitrate + "kbps");
        if (!out.length && fallback) out.push(fallback);
        return out;
    }
    Flow {
        width: parent.width
        spacing: Style.spacingS
        SignalChip { id: light; visible: root.signalShown; badge: true; sp: Roon.signalPath || ({}); onClicked: root.openSignalPath() }
        TidalMark { visible: root.showFormat && root.source === "tidal" }
        Repeater {
            model: root.showFormat ? root.labels : []
            delegate: Rectangle {
                required property var modelData
                width: lbl.implicitWidth + Style.spacingM * 2
                height: 24
                radius: Style.cornerRadiusS
                color: Style.withAlpha(Style.secondaryContainer, 0.85)
                LineText { id: lbl; anchors.centerIn: parent; text: String(modelData); font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.onSecondaryContainer }
            }
        }
        LineText { visible: root.showFormat && !!(root.file || {}).corrupt; text: "CORRUPT"; color: Style.error; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightBold }
    }
    LinkText {
        visible: root.showFormat && (root.file || {}).loudnessRange !== undefined && (root.file || {}).loudnessRange !== null
        text: "Dynamic range " + (Math.round(((root.file || {}).loudnessRange || 0) * 10) / 10).toFixed(1) + " LU"
        font.pixelSize: Style.fontSizeSmall
        color: Style.onSurfaceVariant
        onActivated: drInfo.get().open()
    }
    Lazy {
        id: drInfo
        LoomDialog {
            id: drInfo
            heading: "Dynamic range"
            dialogWidth: 400
            LineText { width: parent.width; text: "Dynamic range measures the difference in volume between the softest and the loudest portions of a track or album. It is most useful when comparing different releases of the same material."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: drInfo.close() } ]
        }
    }
}
