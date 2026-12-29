pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import qs.DCommon.Common
import Loom
import "Karaoke.js" as Karaoke
import "LyricsModel.js" as LyricsModel

// From dux-music (MIT): Modules/KaraokeLines.qml.
// The karaoke view's lines: the previous, the current and the next one at one size, and the one after them smaller below.
// The current line is told by its color, so nothing grows or shrinks around the line being sung. A duet has a lane per
// voice, each with its own lines, standing side by side. Every line is laid out at full size and drawn smaller, so it
// keeps its wraps while it grows.
Item {
    id: root

    required property LyricsClock controller
    // Karaoke.palette's colors
    required property var colors
    property bool shown: false

    readonly property var items: controller.items
    readonly property var voices: Karaoke.voices(items)
    readonly property bool duet: voices.length > 1
    readonly property var singing: Karaoke.litSides(items, controller.sampleTime, duet)
    // where each lane is now, and where it was placed last: Karaoke.cursors' lanes
    readonly property var tracked: items.length > 0 ? Karaoke.cursors(items, controller.sampleTime, controller.followIndex, duet) : []
    readonly property string trackedKey: tracked.map(lane => lane.cursor + ":" + lane.boundary).join(" ")
    property var lanes: []
    // the newest line of any lane
    readonly property int centreItem: Math.max(-1, ...lanes.map(lane => lane.cursor))
    property real centreTime: -Infinity
    property real now: 0
    readonly property bool needsClock: {
        const at = controller.sampleTime;
        return rows.some(index => {
            const item = items[index];
            if (item?.kind === "break")
                return lanes.some(lane => lane.cursor === index);
            return item && !Style.reduceMotion && LyricsModel.sweeping(item, at, LyricsModel.sweepWindow);
        });
    }

    readonly property bool narrow: width < 720
    readonly property real leadFontSize: Math.round(Math.max(Style.fontSizeXXLarge, Math.min(Style.fontSizeDisplayLarge * 2, height / 12, width / 27)))
    // a break takes the room of a line, so the lines after it keep their places as it begins and ends
    readonly property real breakSize: Math.ceil(leadMeasure.lineHeight)
    readonly property real markSpace: Style.spacingS + Style.spacingXS
    // a changed key arranges the rows again, without motion
    readonly property string frame: [width, height, leadMeasure.lineHeight, backgroundMeasure.lineHeight].join(" ")

    // place by item index: {y, scale, shown, role}
    property var places: ({})
    // the indexes of the items with a row
    property var rows: []
    // only a line change moves the rows; a resize puts them in place at once
    property bool moves: false
    // other lyrics arrive: their rows are placed at once, for the time the controller reads right after
    property bool switching: true
    // a text measures 0 until its component is complete
    property bool canMeasure: false

    function together(item): bool {
        return item.kind === "line" && item.parts.some(part => part.chorus);
    }

    function wrapWidth(item): real {
        const sided = item.kind === "line" && item.parts.some(part => part.side !== 0);
        if (duet && Karaoke.laneOf(item) !== 0)
            return Math.round(width * 0.46);
        if (narrow)
            return Math.round(width * (sided ? 0.92 : 0.96));
        return Math.round(width * (sided ? 0.7 : 0.86));
    }

    function heightOf(item): real {
        const layouts = item.kind === "line" ? LyricsModel.partLayouts(item.parts, wrapWidth(item), leadMeasure, backgroundMeasure, Style.spacingXS) : [];
        return LyricsModel.rowHeight(item, layouts, breakSize, Style.spacingS, Style.spacingXS) + (together(item) ? markSpace : 0);
    }

    function arrange(moving: bool): void {
        if (!canMeasure || width <= 0 || height <= 0)
            return;
        moves = moving && shown && !Style.reduceMotion;
        const window = Karaoke.windowOf(items, lanes).map(row => Object.assign(row, {
                "height": heightOf(items[row.index])
            }));
        const room = {
            "height": height,
            "gap": Style.spacingM,
            "line": breakSize + Style.spacingS * 2,
            "small": 0.6
        };
        const next = {};
        for (const place of Karaoke.place(window, lanes, room))
            next[place.index] = place;
        // a row about to go keeps its last place, or it would change its colors as it is torn down
        for (const index of rows)
            next[index] = next[index] ?? places[index];
        places = next;
        rows = window.map(row => row.index);
    }

    function settled(): void {
        switching = false;
    }

    // a clock that steps back a moment after a lane moved on doesn't bring it back
    onTrackedKeyChanged: {
        if (!controller.jumping && Karaoke.keepsLanes(lanes, tracked, centreTime, controller.sampleTime, LyricsModel.followBackstepSlack))
            return;
        centreTime = controller.sampleTime;
        lanes = tracked;
    }
    onLanesChanged: {
        arrange(!switching);
    }
    onItemsChanged: {
        centreTime = -Infinity;
        switching = true;
        lanes = tracked;
        arrange(false);
        Qt.callLater(settled);
    }
    onFrameChanged: arrange(false)
    Component.onCompleted: {
        canMeasure = true;
        now = controller.currentTime();
        lanes = tracked;
        arrange(false);
        Qt.callLater(settled);
    }

    readonly property real sampleTime: controller.sampleTime
    onSampleTimeChanged: {
        if (!clock.running)
            now = sampleTime;
    }

    FrameAnimation {
        id: clock
        running: root.shown && root.controller.active && root.controller.synced && root.controller.playing && root.needsClock
        onTriggered: {
            root.now = root.controller.currentTime();
        }
        onRunningChanged: root.now = root.controller.currentTime()
    }

    LineMeasure {
        id: leadMeasure
        font.pixelSize: root.leadFontSize
        font.weight: Style.fontWeightBold
    }

    LineMeasure {
        id: backgroundMeasure
        font.pixelSize: Math.round(root.leadFontSize * Style.fontSizeLarge / Style.fontSizeXLarge)
        font.weight: Style.fontWeightMedium
    }

    Repeater {
        // keeps the rows that stay, so they move instead of being built again
        model: ScriptModel {
            values: root.rows
        }

        Item {
            id: row

            required property int modelData
            readonly property var item: root.items[modelData] ?? {
                "kind": "plain",
                "text": ""
            }
            readonly property var place: root.places[modelData] ?? null
            // 0.5 and -0.5 are roles too
            readonly property real role: place?.role ?? 0
            readonly property bool together: root.together(item)
            // -1 or 1 with every part at that singer's side, else 0
            readonly property int side: Karaoke.laneOf(item)
            // the current one, and any other line voices are still or already singing
            readonly property bool lit: role === 0 || Karaoke.isSung(root.items, modelData, root.sampleTime)
            readonly property bool past: role < 0 && !lit
            // the time a line takes to move, paced to the song by the controller
            readonly property int moveDuration: Math.round((root.items[root.centreItem]?.move ?? LyricsModel.moveMin) * 1000)

            width: root.width
            height: line.height + (together ? root.markSpace : 0)
            y: place?.y ?? 0
            scale: place?.scale ?? 1
            opacity: place?.shown ? 1 : 0
            visible: opacity > 0
            transformOrigin: side === 0 ? Item.Top : (side < 0) ? Item.TopLeft : Item.TopRight

            Behavior on y {
                enabled: root.moves
                NumberAnimation {
                    duration: row.moveDuration
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: LyricsModel.trackCurve
                }
            }

            Behavior on scale {
                enabled: root.moves
                NumberAnimation {
                    duration: row.moveDuration
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: LyricsModel.trackCurve
                }
            }

            Behavior on opacity {
                enabled: root.moves
                NumberAnimation {
                    duration: Style.expressiveDurations.expressiveEffects
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: Style.expressiveCurves.expressiveEffects
                }
            }

            LyricsLine {
                id: line
                width: parent.width
                wrapWidth: root.wrapWidth(row.item)
                index: row.modelData
                item: row.item
                controller: root.controller
                accents: row.past ? root.colors.past : root.colors.sung
                unsungColor: row.lit ? root.colors.ready : row.past ? root.colors.gone : root.colors.waiting
                sweepReach: 2
                markerWidth: Style.spacingXS
                interactive: false
                // the next line too: without word timing its fade begins before it starts
                clock: row.lit || row.role === 1 ? root.now : row.role < 0 ? Infinity : -1
                promoted: row.lit
                following: false
                playing: root.shown && root.controller.playing
                animationsEnabled: !Style.reduceMotion
                leadFontSize: root.leadFontSize
                leadMetrics: leadMeasure
                backgroundMetrics: backgroundMeasure
                breakSize: root.breakSize
            }

            // both voices' colors under a line they sing together
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                visible: row.together

                Repeater {
                    model: 2

                    Rectangle {
                        required property int index
                        width: Style.spacingXL * 2
                        height: Style.spacingXS
                        topLeftRadius: (index === 0) ? height / 2 : 0
                        bottomLeftRadius: topLeftRadius
                        topRightRadius: (index === 1) ? height / 2 : 0
                        bottomRightRadius: topRightRadius
                        color: root.colors.sung[index]
                    }
                }
            }
        }
    }

    // The text type that draws the lines measures them. Widths are kept, as every resize lays the lines out again.
    component LineMeasure: Item {
        id: measure
        property alias font: probe.font
        readonly property real lineHeight: metrics.height
        property var widths: new Map()
        property string measured: ""
        visible: false
        function advanceWidth(text) {
            const used = [font.family, font.pixelSize, font.weight].join();
            if (used !== measured) { measured = used; widths.clear(); }
            const known = widths.get(text);
            if (known !== undefined) return known;
            probe.text = text;
            const w = probe.implicitWidth;
            if (w > 0 || text === "") widths.set(text, w);
            return w;
        }
        LineText { id: probe; visible: false; wrapMode: Text.NoWrap; elide: Text.ElideNone }
        FontMetrics { id: metrics; font: probe.font }
    }
}
