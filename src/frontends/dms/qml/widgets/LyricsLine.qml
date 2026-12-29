pragma ComponentBehavior: Bound

import QtQuick
import qs.DCommon.Widgets
import Loom
import "LyricsModel.js" as LyricsModel
import qs.DCommon.Common

// One row of the synced lyrics (a line group or an instrumental break): lines that wait or are done rest small and
// translucent, the sung line is full size in the accent, a line playback leaves lingers lit a moment before it
// dims, and every row moves into place paced by its line's `move` (LyricsView pushes them).
// Adapted from Dux Modular Shell (MIT): Modules/DDash/Media/LyricsLine.qml.
Item {
    id: root

    required property var item
    required property int index
    required property var controller
    // The playback time for the lines around the centre, -1 ahead of it and Infinity behind it.
    property real clock: -1
    property bool promoted: false
    property bool synced: true
    // Single-voice lines centred, or on the reading side (the host's choice).
    property bool centred: true
    property bool following: true
    property bool playing: false
    property bool sweep: true
    property bool animationsEnabled: true
    property real leadFontSize: Style.fontSizeXLarge
    property Item leadMetrics: null
    property Item backgroundMetrics: null
    property real breakSize: 32
    // Lead, second and further voices (duets); the view passes the theme's accents.
    property var accents: [Style.primary, Style.tertiary, Style.secondary]
    readonly property color leadAccent: accents[0]
    // The karaoke view's: the width the text wraps at, one colour for all words still to be sung (null: a paler accent), a
    // sharp fill with a bar and a glow at the place in the song, and no seeking.
    property real wrapWidth: width
    property var unsungColor: null
    property real sweepReach: -1
    property real markerWidth: 0
    property bool interactive: true
    property real shift: 0
    // A line that playback moves on from keeps its highlight a moment before it dims.
    property bool lingering: false
    // A line left by a seek turns inactive at once and stays unsung until the dimming hides its real fill.
    property bool holding: false
    property real ringProgress: 0

    readonly property bool isBreak: item.kind === "break"
    // The move into the centre paces itself to the song, see LyricsController.prepareLines.
    readonly property int moveDuration: Math.round((item.move ?? LyricsModel.moveMin) * 1000)
    readonly property bool isPlain: item.kind === "plain"
    readonly property bool lit: promoted || lingering
    readonly property real shownClock: holding ? -1 : clock
    readonly property real breakProgress: isBreak ? Math.max(0, Math.min(1, (clock - item.t) / (item.e - item.t))) : 0
    // Lines that wait or are done rest in one translucent colour, a single fade instead of a colour and
    // an opacity that move at different paces. While browsing every line stays fully visible.
    readonly property color restingColor: Style.withAlpha(Style.onSurfaceVariant, synced && following ? LyricsModel.lineInactiveAlpha : 1)
    readonly property bool shrunk: synced && following && !isPlain && !promoted
    // Every part is wrapped here, so the height is known when the row is created. A height that
    // settles a frame later moves the rows around it while the view scrolls past. Measuring writes
    // the probe's text, so this is rebuilt from handlers rather than bound.
    property var layouts: []
    readonly property font leadFont: leadMetrics?.font ?? Qt.font({})
    readonly property font backgroundFont: backgroundMetrics?.font ?? Qt.font({})

    signal activated

    function relayout() {
        if (item.kind !== "line" || wrapWidth <= 0 || !leadMetrics || !backgroundMetrics) {
            layouts = [];
            return;
        }
        layouts = LyricsModel.partLayouts(item.group.parts, wrapWidth, leadMetrics, backgroundMetrics, Style.spacingXS);
    }

    onWrapWidthChanged: relayout()
    onItemChanged: relayout()
    onLeadFontChanged: relayout()
    onBackgroundFontChanged: relayout()
    // A new size reaches the font before its metrics: lay out again once the line height follows, or the rows keep
    // the old height and clip the new glyphs.
    readonly property real leadLineHeight: leadMetrics ? leadMetrics.lineHeight : 0
    readonly property real backgroundLineHeight: backgroundMetrics ? backgroundMetrics.lineHeight : 0
    onLeadLineHeightChanged: relayout()
    onBackgroundLineHeightChanged: relayout()
    Component.onCompleted: relayout()

    // The push starts from where the line was, so the view can snap and the lines catch up.
    function push(delta, delay) {
        pushMotion.stop();
        shift += delta;
        pushPause.duration = delay;
        pushMotion.start();
    }

    function settle() {
        pushMotion.stop();
        shift = 0;
    }

    onPromotedChanged: {
        lingerTimer.stop();
        fadeTimer.stop();
        lingering = !promoted && !controller.jumping;
        holding = !promoted && controller.jumping;
        if (holding) {
            ringProgress = 0;
            fadeTimer.start();
        } else if (lingering) {
            lingerTimer.start();
        }
    }

    implicitHeight: isPlain ? plainLoader.height + Style.spacingS * 2 : LyricsModel.rowHeight(item, layouts, breakSize, Style.spacingS, Style.spacingXS)
    height: implicitHeight
    Accessible.role: Accessible.StaticText
    Accessible.name: isBreak ? "Instrumental" : isPlain ? item.text : item.group.x
    ListView.onPooled: settle()
    ListView.onReused: {
        settle();
        lingerTimer.stop();
        fadeTimer.stop();
        lingering = false;
        holding = false;
        ringProgress = 0;
    }

    // Only the active break shows its progress, every other one rests empty like an unsung line. A
    // break that playback moves on from keeps its arc while it fades and empties once it is dim.
    Binding {
        target: root
        property: "ringProgress"
        value: root.breakProgress
        when: root.isBreak && root.lit
        restoreMode: Binding.RestoreNone
    }

    Timer {
        id: lingerTimer
        interval: LyricsModel.lineLinger
        onTriggered: {
            root.lingering = false;
            fadeTimer.start();
        }
    }

    Timer {
        id: fadeTimer
        interval: root.moveDuration
        onTriggered: {
            root.holding = false;
            root.ringProgress = 0;
        }
    }

    SequentialAnimation {
        id: pushMotion

        PauseAnimation {
            id: pushPause
        }

        NumberAnimation {
            target: root
            property: "shift"
            to: 0
            duration: root.moveDuration
            easing.type: Easing.BezierSpline
            easing.bezierCurve: LyricsModel.trackCurve
        }
    }

    Item {
        id: face

        width: root.width
        height: root.height
        transform: Translate {
            y: root.shift
        }

        Repeater {
            model: root.layouts

            LyricsPart {
                required property var modelData

                y: Style.spacingS + modelData.y
                width: face.width
                layout: modelData
            }
        }

        Loader {
            id: breakLoader

            y: Style.spacingS
            x: root.centred ? (parent.width - width) / 2 : 0
            width: root.breakSize
            height: root.breakSize
            active: root.isBreak
            scale: root.shrunk ? LyricsModel.lineInactiveScale : 1

            Behavior on scale {
                enabled: root.animationsEnabled
                NumberAnimation {
                    duration: root.moveDuration
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: LyricsModel.trackCurve
                }
            }

            sourceComponent: DCircularWavyProgress {
                progress: root.ringProgress
                color: root.lit ? root.leadAccent : root.unsungColor ?? root.restingColor
                trackColor: root.lit && root.following ? Style.withAlpha(root.leadAccent, LyricsModel.restAlpha) : root.restingColor
                waveSpeed: root.promoted && root.playing && root.animationsEnabled ? wavelength : 0

                Behavior on color {
                    enabled: root.animationsEnabled
                    ColorAnimation {
                        duration: root.moveDuration
                    }
                }

                Behavior on trackColor {
                    enabled: root.animationsEnabled
                    ColorAnimation {
                        duration: root.moveDuration
                    }
                }
            }
        }

        Loader {
            id: plainLoader

            y: Style.spacingS
            width: parent.width
            active: root.isPlain

            sourceComponent: LineText {
                text: root.item.text || " "
                color: Style.onSurfaceVariant
                font.pixelSize: root.leadFontSize
                font.weight: Style.fontWeightMedium
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                Accessible.ignored: true
            }
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.interactive && !root.isPlain && root.controller.canSeekLines
            cursorShape: Qt.PointingHandCursor
            onClicked: root.activated()
        }
    }

    component LyricsPart: Item {
        id: lyricsPart

        required property var layout

        readonly property var part: layout.part
        readonly property bool timed: part.w.length > 0
        readonly property bool rtl: LyricsModel.isRtl(part.x)
        readonly property int alignment: part.side === 0 ? (root.centred ? Text.AlignHCenter : rtl ? Text.AlignRight : Text.AlignLeft)
                                                         : (part.side < 0) !== rtl ? Text.AlignLeft : Text.AlignRight
        // Shrinks towards its own side, so a left-aligned line stays on its edge.
        transformOrigin: alignment === Text.AlignLeft ? Item.Left : alignment === Text.AlignRight ? Item.Right : Item.Center
        readonly property bool sung: root.shownClock >= part.t
        // A background part can still be sung after its line left the centre.
        readonly property bool lit: root.lit || (sung && root.shownClock < part.e)
        // Duets keep a colour per singer, a single voice takes the first one.
        readonly property color accent: {
            if (part.side !== 0)
                return root.accents[part.voiceIndex % root.accents.length];
            return root.leadAccent;
        }
        // While browsing every line rests in the same colour, so the playing one reads by its fill alone.
        readonly property color restColor: root.unsungColor ?? (lit && root.following ? Style.withAlpha(accent, LyricsModel.restAlpha) : root.restingColor)
        readonly property color fillColor: lit || root.unsungColor !== null ? accent : root.restingColor

        height: layout.rows.length * layout.rowHeight
        // A background part still being sung keeps its size while the rest of its line shrinks. A lead
        // part that is still finishing as the next line moves in shrinks with its line.
        scale: root.shrunk && !(part.background && root.clock >= part.t && root.clock < part.e) ? LyricsModel.lineInactiveScale : 1
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true

        Behavior on scale {
            enabled: root.animationsEnabled
            NumberAnimation {
                duration: root.moveDuration
                easing.type: Easing.BezierSpline
                easing.bezierCurve: LyricsModel.trackCurve
            }
        }

        Repeater {
            model: lyricsPart.layout.rows

            Item {
                id: row

                required property var modelData
                required property int index
                // The edge sweeps each cue over its own time with a soft lead ahead of it, wide enough
                // to glide through a short syllable instead of flicking across it. Line timed parts
                // have no cues, so the whole line changes colour when it starts.
                readonly property real lead: root.sweep && root.sweepReach >= 0 ? root.sweepReach : root.sweep ? lyricsPart.layout.rowHeight * LyricsModel.sweepLead : 0
                readonly property real edge: {
                    if (!lyricsPart.timed || width <= 0)
                        return 0;
                    const edge = root.sweep ? LyricsModel.smoothEdge(modelData.segments, root.shownClock, lead, LyricsModel.sweepWindow) : LyricsModel.fillEdge(modelData.segments, root.shownClock, false, 0);
                    return Math.min(1, edge / width);
                }
                readonly property real feather: width > 0 ? lead / width : 0
                readonly property color restColor: !lyricsPart.timed && lyricsPart.sung ? lyricsPart.fillColor : lyricsPart.restColor

                x: Math.round(lyricsPart.alignment === Text.AlignLeft ? 0 : lyricsPart.alignment === Text.AlignRight ? lyricsPart.width - width : (lyricsPart.width - width) / 2)
                y: index * lyricsPart.layout.rowHeight
                width: modelData.width
                height: lyricsPart.layout.rowHeight

                LineText {
                    id: glyphs
                    width: row.width
                    height: row.height
                    text: row.modelData.text
                    font: lyricsPart.layout.font
                    // Only the coverage reaches the shader, the colour is applied there.
                    color: Style.onSurface
                    wrapMode: Text.NoWrap
                    Accessible.ignored: true
                }

                ShaderEffectSource {
                    id: glyphSource
                    sourceItem: glyphs
                    hideSource: true
                    smooth: true
                }

                // The place in the song, on the row the fill runs through.
                Loader {
                    readonly property real reached: row.edge + row.feather / 2
                    active: root.markerWidth > 0 && lyricsPart.lit && lyricsPart.timed && reached > 0 && reached < 1
                    x: Math.round((lyricsPart.rtl ? 1 - reached : reached) * row.width - width / 2)
                    width: row.height * 0.6
                    height: row.height
                    sourceComponent: Item {
                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2
                            opacity: 0.35
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: Style.withAlpha(lyricsPart.fillColor, 0) }
                                GradientStop { position: 0.5; color: lyricsPart.fillColor }
                                GradientStop { position: 1; color: Style.withAlpha(lyricsPart.fillColor, 0) }
                            }
                        }
                        Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: root.markerWidth; height: parent.height; radius: width / 2; color: lyricsPart.fillColor }
                    }
                }

                ShaderEffect {
                    anchors.fill: parent
                    property var source: glyphSource
                    property color restColor: row.restColor
                    property color fillColor: lyricsPart.fillColor
                    property real edge: row.edge
                    property real feather: row.feather
                    property real rtl: lyricsPart.rtl ? 1 : 0
                    fragmentShader: "qrc:/loom/shaders/lyrics_fill.frag.qsb"

                    Behavior on restColor {
                        enabled: root.animationsEnabled
                        ColorAnimation {
                            duration: root.moveDuration
                        }
                    }

                    Behavior on fillColor {
                        enabled: root.animationsEnabled
                        ColorAnimation {
                            duration: root.moveDuration
                        }
                    }
                }
            }
        }
    }
}
