pragma ComponentBehavior: Bound

import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom
import "../widgets/Karaoke.js" as Karaoke

// The synced lyrics big over the whole of Now Playing, to sing along: the line being sung with the ones around it, a side
// and a colour per voice in a duet, the track above, and the seek bar, the transport and what plays next below. Main opens
// and closes it (Now Playing's microphone button, Esc). From dux-music (MIT): Modules/KaraokeView.qml, KaraokeStage.qml.
Rectangle {
    id: root
    property var bar
    property bool open: false
    property bool shown: open
    property real topInset: 64
    readonly property bool ready: song.synced && song.lines.length > 0
    readonly property bool duet: ready && lines.voices.length > 1
    readonly property bool narrow: width < 720
    readonly property real margin: narrow ? Style.spacingL : Style.spacingXL
    readonly property var colors: {
        const solid = c => Style.withAlpha(c, 1);
        return Karaoke.palette(solid(Style.cardSurface), solid(Style.surfaceText), [Style.primary, Style.tertiary, Style.secondary].map(solid), duet, Karaoke.coloured([Style.primary, Style.tertiary, Style.secondary, Style.primaryContainer, Style.tertiaryContainer].map(solid)));
    }
    // The queue's row after the playing one; none while one track loops.
    property string nextTitle: ""
    function findNext() {
        let found = "";
        for (let i = 0; i < Roon.queue.count - 1; i++)
            if (Roon.queue.get(i).current) { found = Roon.queue.get(i + 1).title || ""; break; }
        nextTitle = bar.zone.loop === "loop_one" ? "" : found;
    }
    signal close
    color: colors.sides[0]
    onOpenChanged: if (open) { findNext(); closer.forceActiveFocus(); }
    Component.onCompleted: { findNext(); closer.forceActiveFocus(); }
    Connections {
        target: Roon.queue
        function onModelReset() { Qt.callLater(root.findNext); }
        function onRowsInserted() { Qt.callLater(root.findNext); }
        function onRowsRemoved() { Qt.callLater(root.findNext); }
        function onRowsMoved() { Qt.callLater(root.findNext); }
        function onDataChanged() { Qt.callLater(root.findNext); }
    }
    LyricsClock { id: song; active: root.shown; leadShare: 1 }

    // Nothing under the view gets a click, and its free room at the top moves the window.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: w => w.accepted = true }
    MouseArea { width: parent.width; height: root.topInset; onPressed: if (Window.window) Window.window.startSystemMove() }

    // Each singer's side in its own colour, blending in the middle.
    Rectangle {
        anchors.fill: parent
        visible: root.duet
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.38; color: root.colors.sides[0] }
            GradientStop { position: 0.62; color: root.colors.sides[1] }
        }
    }
    // Brighter while its voice sings: one side, or the whole view for one voice.
    component SungSide: Rectangle {
        id: side
        required property int home
        property int voice: -1
        property int lastVoice: home     // the colour stays while the side fades
        readonly property color ink: root.colors.singing[lastVoice % root.colors.singing.length]
        readonly property color rest: Style.withAlpha(root.colors.sides[home], 0)
        onVoiceChanged: if (voice >= 0) lastVoice = voice
        x: home === 0 ? 0 : parent.width - width
        width: root.duet ? Math.ceil(parent.width / 2) : parent.width
        height: parent.height
        opacity: voice >= 0 ? 1 : 0
        visible: opacity > 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: side.home === 0 || !root.duet ? side.ink : side.rest }
            GradientStop { position: 1; color: side.home === 0 && root.duet ? side.rest : side.ink }
        }
        Behavior on opacity { enabled: !Style.reduceMotion && root.shown; NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
    }
    SungSide { home: 0; voice: root.ready ? lines.singing.start : -1 }
    SungSide { home: 1; voice: root.duet ? lines.singing.end : -1 }

    Item {
        id: header
        x: root.margin
        y: Math.max(Style.spacingM, (root.topInset - closer.height) / 2)
        width: parent.width - root.margin * 2
        height: Math.max(closer.height, track.height)
        Column {
            id: track
            anchors.left: parent.left
            anchors.right: legend.visible ? legend.left : closer.left
            anchors.rightMargin: Style.spacingL
            anchors.verticalCenter: parent.verticalCenter
            TextSlide { width: parent.width; text: root.bar.np.title || ""; direction: root.bar.slide; color: root.colors.text; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            TextSlide { width: parent.width; text: root.bar.np.artist || ""; direction: root.bar.slide; color: root.colors.waiting; font.pixelSize: Style.fontSizeMedium }
        }
        Row {
            id: legend
            anchors.right: closer.left
            anchors.rightMargin: Style.spacingL
            anchors.verticalCenter: parent.verticalCenter
            visible: root.duet
            spacing: Style.spacingL
            Repeater {
                model: root.duet ? lines.voices : []
                Row {
                    id: voice
                    required property var modelData
                    spacing: Style.spacingS
                    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: Style.spacingM; height: width; radius: width / 2; color: root.colors.sung[voice.modelData.index % root.colors.sung.length] }
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: (root.narrow ? "" : "Voice ") + (voice.modelData.index + 1); color: root.colors.text; font.weight: Style.fontWeightMedium }
                }
            }
        }
        LoomIconButton {
            id: closer
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            buttonSize: Style.buttonHeightS
            iconName: "close"
            variant: "tonal"
            tooltipText: "Close karaoke (Esc)"
            onClicked: root.close()
        }
    }

    KaraokeLines {
        id: lines
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: footer.top
        anchors.leftMargin: root.narrow ? Style.spacingL : Style.spacingXL * 2
        anchors.rightMargin: anchors.leftMargin
        anchors.topMargin: Style.spacingL
        anchors.bottomMargin: Style.spacingL
        visible: root.ready
        controller: song
        colors: root.colors
        shown: root.shown
    }
    // The next track may have no real-time lyrics; the view waits for one that does.
    LineText {
        anchors.centerIn: lines
        width: lines.width
        visible: !root.ready
        text: root.bar.np.title ? "No real-time lyrics for this track" : "Nothing playing"
        color: root.colors.text
        font.pixelSize: Style.fontSizeXLarge
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }

    Item {
        id: footer
        x: root.margin
        y: parent.height - height - root.margin
        width: parent.width - root.margin * 2
        height: root.narrow ? position.height + Style.spacingS + transport.height : Math.max(position.height, transport.height)
        Column {
            id: position
            x: Math.round((parent.width - width) / 2)
            y: root.narrow ? 0 : Math.round((parent.height - height) / 2)
            width: root.narrow ? parent.width : Math.min(560, parent.width - (transport.width + Style.spacingL) * 2)
            DSeekbar {
                width: parent.width
                length: root.bar.np.length || 0
                position: Roon.position
                playing: root.bar.playing
                shown: root.shown
                waveform: Roon.waveform
                onSeekRequested: s => Roon.seek(s)
            }
            Item {
                width: parent.width
                height: elapsed.height
                LineText { id: elapsed; text: root.bar.np.title ? Ui.formatTime(Roon.position) : ""; font.pixelSize: Style.fontSizeSmall; color: root.colors.waiting }
                LineText { anchors.right: parent.right; text: root.bar.np.length ? Ui.formatTime(root.bar.np.length) : ""; font.pixelSize: Style.fontSizeSmall; color: root.colors.waiting }
            }
        }
        Row {
            id: transport
            x: root.narrow ? Math.round((parent.width - width) / 2) : 0
            y: root.narrow ? parent.height - height : Math.round((parent.height - height) / 2)
            spacing: Style.spacingS
            LoomIconButton { anchors.verticalCenter: parent.verticalCenter; buttonSize: 48; variant: "tonal"; iconName: "skip_previous"; iconFilled: true; tooltipText: "Previous (Ctrl+J)"; enabled: root.bar.zone.canPrevious !== false; onClicked: root.bar.previous() }
            PlayButton { bar: root.bar; width: 88; height: Style.buttonHeightM }
            LoomIconButton { anchors.verticalCenter: parent.verticalCenter; buttonSize: 48; variant: "tonal"; iconName: root.bar.skipOnly ? "fast_forward" : "skip_next"; iconFilled: true; tooltipText: root.bar.skipOnly ? "Skip" : "Next (Ctrl+K)"; enabled: root.bar.zone.canNext !== false || !!root.bar.zone.canSkip; onClicked: root.bar.next() }
        }
        Column {
            readonly property real room: (root.narrow ? (parent.width - transport.width) / 2 : (parent.width - position.width) / 2) - Style.spacingL
            visible: root.nextTitle !== "" && room >= 72
            width: Math.max(0, room)
            x: parent.width - width
            y: Math.round(transport.y + (transport.height - height) / 2)
            LineText { width: parent.width; text: "Next"; color: root.colors.waiting; font.pixelSize: Style.fontSizeSmall; horizontalAlignment: Text.AlignRight }
            LineText { width: parent.width; text: root.nextTitle; color: root.colors.text; font.weight: Style.fontWeightMedium; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight }
        }
    }
}
