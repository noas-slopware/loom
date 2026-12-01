import QtQuick
import Loom

// Now Playing's format line (Roon, settings.nowplaying_format): the service mark for a streaming
// track, then small caps labels for the format, sample rate, bit depth (lossless), channels, MQA
// rate, bitrate (lossy) and a red CORRUPT; under it "Dynamic range" with its LU value, which opens
// Roon's explanation (menu_loudness_info). `file` is nowPlayingFile.file; `fallback` the album's format.
Column {
    id: root
    property var file: ({})
    property string source: ""
    property string fallback: ""
    spacing: Ui.spacingXS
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
        spacing: Ui.spacingS
        TidalMark { visible: root.source === "tidal" }
        Repeater {
            model: root.labels
            delegate: Rectangle {
                required property var modelData
                width: lbl.implicitWidth + Ui.spacingM * 2
                height: 24
                radius: Theme.radius("s")
                color: Theme.withAlpha(Theme.secondaryContainer, 0.85)
                StyledText { id: lbl; anchors.centerIn: parent; text: String(modelData).toUpperCase(); font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSecondaryContainer }
            }
        }
        StyledText { visible: !!(root.file || {}).corrupt; text: "CORRUPT"; color: Theme.error; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightBold }
    }
    LinkText {
        visible: (root.file || {}).loudnessRange !== undefined && (root.file || {}).loudnessRange !== null
        text: "Dynamic range " + (Math.round(((root.file || {}).loudnessRange || 0) * 10) / 10).toFixed(1) + " LU"
        font.pixelSize: Ui.fontSizeSmall
        color: Theme.onSurfaceVariant
        onActivated: drInfo.open()
    }
    DDialog {
        id: drInfo
        heading: "Dynamic range"
        dialogWidth: 400
        StyledText { width: parent.width; text: "Dynamic range measures the difference in volume between the softest and the loudest portions of a track or album. It is most useful when comparing different releases of the same material."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LinkText { text: "More info"; color: Theme.primary; onActivated: Ui.openWeb("http://go.roonlabs.com/Roon/kbdynamicrange") }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: drInfo.close() } ]
    }
}
