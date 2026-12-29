import QtQuick
import Loom
import qs.DCommon.Common

// The recap's music (prop yearOnRecordSound, call yearOnRecordSoundtrack; loomd plays it): mute, a volume slider that opens to
// the left of it, and a small equalizer that pauses and plays. There only while loomd has something to play.
Rectangle {
    id: root
    property var c                       // the page's colours (Yor.js scheme)
    property bool narrow: false
    readonly property var sound: Roon.yearOnRecordSound || ({})
    readonly property string state_: sound.state || ""
    readonly property bool there: state_ !== ""
    readonly property bool playing: state_ === "playing"
    // What was asked for last, shown until loomd says it: the slider doesn't jump back between two answers.
    property real want: -1
    readonly property real volume: want >= 0 ? want : Math.max(0, Math.min(1, sound.volume || 0))
    readonly property bool silent: want >= 0 ? want === 0 : !!sound.muted || volume === 0
    property bool held: false            // opened by a long press; closes by itself
    readonly property bool open: there && (held || (hover.hovered && !eq.hovered) || slider.dragging || mute.activeFocus || volumeKeys.activeFocus)

    function tell(args) { Roon.muse("yearOnRecordSoundtrack", args); }
    function toggle() { if (there) tell({ action: playing ? "pause" : "resume" }); }
    function toggleMuted() { want = -1; pace.stop(); tell({ muted: !silent }); }
    function setVolume(v) {
        const to = Math.max(0, Math.min(1, Math.round(v * 100) / 100));
        if (held) hold.restart();
        if (to === want) return;
        want = to;
        settle.stop();
        if (!pace.running) pace.start();
    }
    function hold_() { held = true; hold.restart(); }

    // The width the slider has, growing as it opens.
    property real room: open ? volumeKeys.width + Style.spacingM + Style.spacingXS : 0
    Behavior on room { enabled: !Style.reduceMotion; NumberAnimation { duration: Style.expressiveDurations.expressiveFastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial } }

    visible: there
    implicitWidth: mute.width + eq.width + room
    implicitHeight: Style.buttonHeightS
    radius: height / 2
    color: c.fill

    onSoundChanged: if (want >= 0 && !pace.running && !slider.dragging && Math.abs((sound.volume || 0) - want) < 0.011) want = -1
    onThereChanged: if (!there) { held = false; want = -1; }
    // One call a frame at most while the slider moves.
    Timer { id: pace; interval: 16; onTriggered: { root.tell({ volume: root.want }); settle.restart(); } }
    Timer { id: settle; interval: 1000; onTriggered: if (!slider.dragging) root.want = -1 }
    Timer { id: hold; interval: 4000; onTriggered: root.held = false }

    // The pointer anywhere but on the equalizer opens the slider.
    HoverHandler { id: hover; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus }
    // In the tab order: mute, the slider it opened, the equalizer.
    LoomIconButton {
        id: mute
        anchors.right: eq.left
        iconName: root.silent ? "volume_off" : root.volume < 0.5 ? "volume_down" : "volume_up"
        iconColor: root.c.fg
        focusRingColor: root.c.accent
        tooltipText: root.silent ? "Unmute music" : "Mute music"
        onClicked: if (!press.consumeClick()) root.toggleMuted()
        ContextTap { id: press; onRequested: root.hold_() }
    }
    Item {
        id: volumeKeys
        x: Style.spacingM
        width: root.narrow ? 84 : 120
        height: root.height
        // In the tab order as soon as it opens, on the screen once there is room for it.
        visible: root.open
        opacity: root.room >= width ? 1 : 0
        activeFocusOnTab: true
        Accessible.role: Accessible.Slider
        Accessible.name: "Music volume"
        Accessible.onIncreaseAction: root.setVolume(root.volume + 0.05)
        Accessible.onDecreaseAction: root.setVolume(root.volume - 0.05)
        Keys.onPressed: ev => {
            const v = { [Qt.Key_Left]: root.volume - 0.05, [Qt.Key_Down]: root.volume - 0.05, [Qt.Key_Right]: root.volume + 0.05, [Qt.Key_Up]: root.volume + 0.05, [Qt.Key_Home]: 0, [Qt.Key_End]: 1 }[ev.key];
            if (v === undefined && ev.key !== Qt.Key_Space) return;
            if (v !== undefined) root.setVolume(v);
            ev.accepted = true;
        }
        LoomSlider {
            id: slider
            anchors.fill: parent
            enabled: volumeKeys.opacity > 0   // until it shows, a press belongs to the button
            from: 0; to: 1
            value: root.volume
            trackHeight: 12
            handleHeight: 24
            showStops: false
            fillColor: root.c.accent
            trackColor: Style.withAlpha(root.c.accent, 0.25)
            Accessible.ignored: true
            onMoved: v => root.setVolume(v)
            onReleased: settle.restart()
        }
        Rectangle { visible: volumeKeys.activeFocus; anchors.fill: parent; anchors.margins: -2; anchors.leftMargin: -6; anchors.rightMargin: -6; radius: height / 2; color: "transparent"; border.width: 2; border.color: root.c.accent }
    }
    LoomIconButton {
        id: eq
        anchors.right: parent.right
        iconColor: root.c.fg
        focusRingColor: root.c.accent
        tooltipText: (root.playing ? "Pause music" : "Play music") + " (Space)"
        onClicked: root.toggle()
        // Four bars, stepped a few times a second while it plays; at rest they lie low.
        Item {
            id: bars
            anchors.centerIn: parent
            width: 18
            height: 16
            property int beat: 0
            readonly property var steps: [[7, 12, 16, 10, 5, 9, 14, 11], [14, 9, 5, 11, 16, 12, 7, 10], [5, 10, 13, 16, 9, 6, 11, 15], [11, 15, 8, 5, 10, 14, 9, 6]]
            Repeater {
                model: 4
                delegate: Rectangle {
                    required property int index
                    x: index * 5
                    width: 3
                    radius: 1.5
                    height: root.playing ? bars.steps[index][bars.beat] : 4
                    y: bars.height - height
                    color: root.c.fg
                }
            }
            Timer {
                interval: 150
                repeat: true
                running: root.playing && root.visible && !Style.reduceMotion && !!bars.Window.window && bars.Window.window.visibility !== Window.Minimized
                onTriggered: bars.beat = (bars.beat + 1) % 8
            }
        }
    }
}
