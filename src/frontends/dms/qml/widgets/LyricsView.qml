import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import Loom
import "LyricsModel.js" as LyricsModel

// Lyrics for what plays. Synced: Dux Modular Shell's lyrics motion. The sung line is full size in the accent,
// the others rest small and translucent; a line playback leaves lingers lit a moment, then dims. The view keeps
// the sung line in the middle: on a line change it snaps there and every row is pushed back by the same distance,
// so the rows catch up one after another, each paced to the time since the line before. A word-timed line fills
// word by word with a soft lead; a line-timed one (Roon's LRC) changes colour when it starts. A gap of more than
// 5 s is an instrumental break with a wavy ring. A click on a line seeks there; scrolling browses, and after 3 s
// (or "Jump to current time") the view follows playback again. Unsynced: plain scrolling text.
// Adapted from Dux Modular Shell (MIT): Modules/DDash/Media/LyricsOverlay.qml and the follow clock of
// Services/LyricsController.qml. Nothing runs while paused: the only timers are one single-shot for the next
// line's lead-in and a frame clock for a break or a word sweep, both while playing.
Item {
    id: root
    property real fontSize: Ui.fontSizeXLarge
    property bool centred: false
    readonly property var lyrics: Roon.lyrics

    readonly property bool animationsEnabled: !Theme.reduceMotion
    readonly property bool sweep: animationsEnabled
    readonly property bool synced: lyrics.synced
    readonly property bool playing: lyrics.playing
    // Lead voice first, then the other singers of a duet.
    readonly property var accents: [Theme.primary, Theme.tertiary, Theme.secondary]

    // --- The follow clock (LyricsController): line groups, the sung group, and the one moving in early.
    property var lines: []
    property var items: []
    property real sampleTime: -1
    property int followIndex: -1
    // True while a seek moves the clock, so a row can tell a jump from playback.
    property bool jumping: false
    readonly property bool canSeekLines: synced
    function rebuild() {
        lines = synced ? LyricsModel.prepare(lyrics.lines, Number(Roon.nowPlaying.length) || 0) : [];
        items = LyricsModel.buildItems(lines, LyricsModel.breakGap);
        resync();
    }
    function resync() {
        leadIn.stop();
        // Hidden, nothing is armed: showing the view resyncs it.
        if (!visible)
            return;
        if (!synced || lines.length === 0) {
            sampleTime = -1;
            followIndex = -1;
            return;
        }
        const at = lyrics.nowMs() / 1000;
        const idx = LyricsModel.indexFor(at, lines);
        // Back in time, or more than one line on: a seek.
        const was = LyricsModel.indexFor(sampleTime, lines);
        jumping = at < sampleTime - 0.05 || Math.abs(idx - was) > 1;
        const upcoming = lines[idx + 1];
        const leadInAt = upcoming ? upcoming.t - upcoming.move * LyricsModel.lineLeadIn : Infinity;
        sampleTime = at;
        followIndex = at >= leadInAt ? idx + 1 : idx;
        jumping = false;
        if (playing && Number.isFinite(leadInAt) && leadInAt > at) {
            leadIn.interval = Math.max(1, Math.round((leadInAt - at) * 1000));
            leadIn.start();
        }
    }
    function seekToTime(t) {
        if (!canSeekLines || !Number.isFinite(t))
            return;
        Roon.seekMs(Math.max(0, Math.round(t * 1000)));
    }
    Timer { id: leadIn; onTriggered: root.resync() }
    Connections {
        target: root.lyrics
        function onChanged() { root.rebuild(); }
        // Line and word starts, play / pause, seeks.
        function onCurrentChanged() { root.resync(); }
    }

    // --- The view (LyricsOverlay).
    property bool following: true
    property real now: 0
    property int pushedItem: -1
    property bool animateFollow: false
    property var heightCache: ({})
    readonly property int trackedCentre: synced ? LyricsModel.centreItem(items, sampleTime, followIndex) : -1
    property int centreItem: -1
    property real centreTime: -Infinity
    // Only a word sweep or a break moves between the clock's ticks.
    readonly property bool needsClock: {
        const item = items[centreItem];
        if (!item)
            return false;
        if (item.kind === "break")
            return true;
        return sweep && item.group.parts.some(part => part.w.length > 0);
    }
    readonly property real leadFontSize: Math.round(fontSize)
    readonly property real breakSize: Math.round(leadFontSize * LyricsModel.breakIndicatorScale)
    // The ends leave room for half a single row line, so scrolling stops with the first or last line centred.
    readonly property real endPadding: Math.max(0, transcript.height / 2 - (leadFontMetrics.lineHeight + Ui.spacingS * 2) / 2)
    readonly property real edgeFade: Math.min(transcript.height * LyricsModel.edgeFadeRatio, Ui.spacingXL * 2)

    // A position correction can set the clock back a second just after the view moved on, which would scroll back
    // to the previous row and forward again a moment later.
    onTrackedCentreChanged: {
        const backstep = synced && trackedCentre >= 0 && trackedCentre === centreItem - 1;
        if (backstep && sampleTime < centreTime && centreTime - sampleTime < LyricsModel.followBackstepSlack)
            return;
        centreTime = sampleTime;
        centreItem = trackedCentre;
    }
    onCentreItemChanged: requestFollow(true)
    onItemsChanged: {
        pushedItem = -1;
        centreTime = -Infinity;
        centreItem = trackedCentre;
        following = true;
        transcript.cancelFlick();
        transcript.positionViewAtBeginning();
        requestFollow(false);
    }
    onSampleTimeChanged: if (!clock.running) now = sampleTime
    onWidthChanged: requestFollow(false)
    onHeightChanged: requestFollow(false)
    onLeadFontSizeChanged: requestFollow(false)
    readonly property real leadLineHeight: leadFontMetrics.lineHeight
    onLeadLineHeightChanged: { heightCache = {}; requestFollow(false); }
    onVisibleChanged: if (visible) { resync(); requestFollow(false); }
    Component.onCompleted: { rebuild(); centreItem = trackedCentre; requestFollow(false); }

    function browse() {
        following = false;
        scrollSpring.snapTo(transcript.contentY);
        settleRows();
        resumeTimer.restart();
    }
    function resume() {
        resumeTimer.stop();
        following = true;
        requestFollow(true);
    }
    // Roon's lyrics follow playback again a moment after she stops scrolling.
    Timer { id: resumeTimer; interval: 3000; onTriggered: root.resume() }

    function requestFollow(animate) {
        animateFollow = animate && (followTimer.running ? animateFollow : true);
        followTimer.restart();
    }
    function settleRows() {
        for (const row of transcript.contentItem.children)
            if (row.settle)
                row.settle();
    }
    // The view snaps to the new centre and every row is pushed back by the same distance, so the rows can catch up
    // one after another: the new line leads and the others follow outwards.
    function followCurrent() {
        const animate = animateFollow && animationsEnabled && pushedItem >= 0 && visible;
        animateFollow = false;
        if (!synced || !following || transcript.count === 0 || !visible)
            return;
        const centre = Math.max(0, centreItem);
        const jump = Math.abs(centre - pushedItem) > 1;
        pushedItem = centre;
        // A scroll on its way retargets to the active line on every step.
        if (scrollSpring.running)
            return;
        transcript.cancelFlick();
        transcript.forceLayout();
        heightCache = {};
        const target = Math.round(centreOffset(centre));
        const delta = target - transcript.contentY;
        if (delta === 0)
            return;
        // Rows far off are only laid out by moving there, so a jump lets the view place them.
        if (!animate && Math.abs(delta) > transcript.height) {
            settleRows();
            transcript.positionViewAtIndex(centre, ListView.Center);
            return;
        }
        // Further than a view away the rows cannot catch up one by one, so the view scrolls there.
        if (animate && Math.abs(delta) > transcript.height) {
            settleRows();
            scrollSpring.snapTo(transcript.contentY);
            scrollSpring.retarget(target);
            return;
        }
        transcript.contentY = target;
        if (!animate) {
            settleRows();
            return;
        }
        transcript.forceLayout();
        for (const row of transcript.contentItem.children) {
            if (!row.push || row.index < 0)
                continue;
            const lag = Math.abs(centre - row.index);
            row.push(delta, jump ? 0 : Math.min(lag, LyricsModel.trackMaxPush) * row.moveDuration * LyricsModel.trackPushShare);
        }
    }
    // The same sum a row makes of its height, so a line without a row is placed exactly.
    function itemHeight(index) {
        const item = items[index];
        if (!item)
            return 0;
        const layouts = item.kind === "line" ? LyricsModel.partLayouts(item.group.parts, transcript.width, leadFontMetrics, backgroundFontMetrics, Ui.spacingXS) : [];
        return LyricsModel.rowHeight(item, layouts, breakSize, Ui.spacingS, Ui.spacingXS);
    }
    // Counted from the row in the middle of the view, which is always laid out for real.
    function centreOffset(centre) {
        let anchor = transcript.itemAtIndex(transcript.indexAt(transcript.width / 2, transcript.contentY + transcript.height / 2));
        if (!anchor)
            anchor = transcript.itemAtIndex(Math.max(0, centreItem));
        if (!anchor)
            return transcript.contentY;
        let y = anchor.y;
        if (centre > anchor.index) {
            for (let i = anchor.index; i < centre; i++)
                y += cachedHeight(i) + transcript.spacing;
        } else {
            for (let i = centre; i < anchor.index; i++)
                y -= cachedHeight(i) + transcript.spacing;
        }
        return y + cachedHeight(centre) / 2 - transcript.height / 2;
    }
    function cachedHeight(index) {
        if (!(index in heightCache))
            heightCache[index] = itemHeight(index);
        return heightCache[index];
    }

    // A critically damped spring keeps its speed when the active line changes on the way, so the scroll bends
    // towards the new line instead of starting over (the shell's SpringMotion, settling in about 650 ms).
    QtObject {
        id: scrollSpring
        readonly property real rate: LyricsModel.scrollRate
        property real value: 0
        property real target: 0
        property real velocity: 0
        property bool running: false
        function snapTo(v) { target = v; value = v; velocity = 0; running = false; }
        function retarget(v) {
            if (!root.animationsEnabled) {
                snapTo(v);
                transcript.contentY = Math.round(v);
                return;
            }
            target = v;
            if (Math.abs(target - value) > 0.5 || Math.abs(velocity) > 10)
                running = true;
        }
        function advance(dt) {
            if (!running || dt <= 0)
                return;
            const x = value - target, e = Math.exp(-rate * dt), b = velocity + rate * x;
            const nx = (x + b * dt) * e;
            const nv = (velocity - rate * b * dt) * e;
            if (Math.abs(nx) <= 0.5 && Math.abs(nv) <= 10) {
                velocity = 0;
                running = false;
                value = target;
            } else {
                velocity = nv;
                value = target + nx;
            }
            transcript.contentY = Math.round(value);
            if (running)
                retarget(root.centreOffset(Math.max(0, root.centreItem)));
        }
    }
    FrameAnimation {
        running: scrollSpring.running && root.visible
        onTriggered: scrollSpring.advance(frameTime)
        onRunningChanged: if (!running && scrollSpring.running) scrollSpring.snapTo(scrollSpring.target)
    }
    Timer { id: followTimer; interval: 0; onTriggered: root.followCurrent() }
    // The playback time for a break's ring or a word sweep, one step per frame while it shows and plays.
    FrameAnimation {
        id: clock
        running: root.visible && root.synced && root.playing && root.needsClock
        onTriggered: root.now = root.lyrics.nowMs() / 1000
        onRunningChanged: root.now = root.lyrics.nowMs() / 1000
    }

    // Rows are measured by the same text type that draws them, so a row never comes out wider than it was laid out.
    component LineMeasure: Item {
        property alias font: probe.font
        readonly property real lineHeight: metrics.height
        visible: false
        function advanceWidth(text) {
            probe.text = text;
            return probe.implicitWidth;
        }
        StyledText { id: probe; visible: false; wrapMode: Text.NoWrap; elide: Text.ElideNone }
        FontMetrics { id: metrics; font: probe.font }
    }
    LineMeasure { id: leadFontMetrics; font.pixelSize: root.leadFontSize; font.weight: Ui.fontWeightBold }
    LineMeasure { id: backgroundFontMetrics; font.pixelSize: Math.round(root.leadFontSize * Ui.fontSizeLarge / Ui.fontSizeXLarge); font.weight: Ui.fontWeightMedium }

    Item {
        id: scroller
        anchors.fill: parent
        anchors.bottomMargin: credit.visible ? credit.height + Ui.spacingS : 0

        ListView {
            id: transcript
            anchors.fill: parent
            visible: root.synced
            model: root.items
            clip: true
            reuseItems: true
            cacheBuffer: Math.max(0, Math.round(height / 2))
            boundsBehavior: Flickable.StopAtBounds
            SmoothWheel {}
            onCountChanged: root.requestFollow(false)
            // Her own scrolling: browse, and follow again 3 s after it ends.
            onMovementStarted: root.browse()
            onMovementEnded: if (!root.following) resumeTimer.restart()
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: root.browse()
            }
            header: Item { width: transcript.width; height: root.endPadding }
            footer: Item { width: transcript.width; height: root.endPadding }
            delegate: LyricsLine {
                id: line
                required property var modelData
                readonly property bool live: Math.abs(index - root.centreItem) <= 1
                // Faded per row rather than through a layer over the view, so a sung word only repaints its own row.
                readonly property real edgeDistance: Math.min(y + height / 2 - transcript.contentY, transcript.contentY + transcript.height - y - height / 2)
                width: transcript.width
                opacity: root.edgeFade > 0 ? Math.max(0, Math.min(1, edgeDistance / root.edgeFade)) : 1
                item: modelData
                controller: root
                clock: line.live ? root.now : line.index < root.centreItem ? Infinity : -1
                promoted: index === root.centreItem
                synced: root.synced
                centred: root.centred
                following: root.following
                playing: root.playing
                sweep: root.sweep
                animationsEnabled: root.animationsEnabled
                accents: root.accents
                leadFontSize: root.leadFontSize
                leadMetrics: leadFontMetrics
                backgroundMetrics: backgroundFontMetrics
                breakSize: root.breakSize
                onActivated: {
                    root.resume();
                    root.seekToTime(line.item.kind === "break" ? line.item.t : root.lines[line.item.line].t);
                }
            }
        }

        // Unsynced lyrics: plain text that scrolls, its top and bottom edges fading out (an alpha mask over the
        // layer, so it works on any backdrop) instead of cutting a line of glyphs in half.
        Item {
            id: plainArea
            anchors.fill: parent
            visible: !root.synced && root.lyrics.plain !== ""
            layer.enabled: visible
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: fadeMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
            Flickable {
                id: plain
                anchors.fill: parent
                topMargin: Ui.spacingXXL
                bottomMargin: Ui.spacingXXL
                contentHeight: plainText.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                // Drawn outside the faded layer, at full strength.
                ScrollBar.vertical: ScrollBar { parent: root; x: root.width - width; y: scroller.y; height: scroller.height }
                SmoothWheel {}
                StyledText {
                    id: plainText
                    width: parent.width
                    text: root.lyrics.plain
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: root.fontSize * 0.85
                    lineHeight: 1.4
                    color: Theme.onSurface
                    horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
                }
            }
        }
    }
    Item {
        id: fadeMask
        width: scroller.width
        height: scroller.height
        visible: false
        layer.enabled: plainArea.visible
        Rectangle {
            id: fadeMaskRect
            anchors.fill: parent
            readonly property real f: height > 0 ? Math.min(0.25, Ui.spacingXXL / height) : 0
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: fadeMaskRect.f; color: "black" }
                GradientStop { position: 1 - fadeMaskRect.f; color: "black" }
                GradientStop { position: 1; color: "transparent" }
            }
        }
    }

    // Roon's jump_to_current_time: back to the sung line after she scrolled away.
    DIconButton {
        visible: root.synced && !root.following
        z: 2
        anchors.right: parent.right
        anchors.bottom: scroller.bottom
        anchors.margins: Ui.spacingS
        variant: "tonal"
        icon: "vertical_align_center"
        tooltip: "Jump to current time"
        onClicked: root.resume()
    }
    StyledText {
        id: credit
        anchors.bottom: parent.bottom
        width: parent.width
        visible: root.lyrics.available && root.lyrics.source !== ""
        text: "Lyrics from " + root.lyrics.source
        font.pixelSize: Ui.fontSizeSmall
        color: Theme.onSurfaceVariant
        horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
    }

    Column {
        anchors.centerIn: parent
        visible: !root.synced && root.lyrics.plain === ""
        spacing: Ui.spacingS
        DIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: root.lyrics.instrumental ? "music_note" : "lyrics"
            size: Ui.iconSizeLarge
        }
        StyledText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.lyrics.loading ? "Looking for lyrics…" : root.lyrics.instrumental ? "Instrumental." : "No lyrics found for this track."
            color: Theme.onSurfaceVariant
        }
    }
}
