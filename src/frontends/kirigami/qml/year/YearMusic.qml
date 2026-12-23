import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The recap's music, which loomd plays (Roon.yearOnRecordSound): mute, volume and play / pause in one pill. The volume opens to
// the left while the pointer or the keyboard is on the pill, on touch by holding the mute button; it lies over what is there.
Item {
    id: root
    property YearStyle look
    readonly property var sound: Roon.yearOnRecordSound || ({})
    readonly property bool playing: sound.state === "playing"
    readonly property bool muted: sound.muted === true
    readonly property bool editing: volume.activeFocus
    readonly property bool open: hover.hovered || volume.pressed || volume.activeFocus || mute.visualFocus || bars.visualFocus

    signal done                            // the volume is set, the keyboard can go back to the page
    function call(args) { Roon.muse("yearOnRecordSoundtrack", args); }
    function toggle() { call({ action: playing ? "pause" : "resume" }); }

    visible: !!sound.state
    implicitWidth: buttons.implicitWidth + 2 * pill.pad
    implicitHeight: buttons.implicitHeight + 2 * pill.pad

    function take() {
        if (!volume.pressed && !sending.running)
            volume.value = Number(sound.volume) || 0;
    }
    onSoundChanged: take()
    Component.onCompleted: take()

    Rectangle {
        id: pill
        readonly property real pad: 2
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: root.width + (root.open ? volume.implicitWidth + 2 * Kirigami.Units.largeSpacing : 0)
        radius: height / 2
        color: root.look ? root.look.mix(root.look.topTint, root.look.base, 0.65) : "transparent"
        border.color: root.look ? root.look.faint : "transparent"

        HoverHandler { id: hover; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus }

        Controls.Slider {
            id: volume
            visible: root.open
            anchors { left: parent.left; leftMargin: Kirigami.Units.largeSpacing * 1.5; verticalCenter: parent.verticalCenter }
            implicitWidth: Kirigami.Units.gridUnit * 6
            width: implicitWidth
            from: 0
            to: 1
            Accessible.name: "Music volume"
            onMoved: if (!sending.running) sending.start()
            // Arrow keys: 5 % (as a stepSize the desktop style would draw a scale of twenty lines under it).
            function step(by) {
                value = Math.max(0, Math.min(1, value + by));
                moved();
            }
            Keys.onLeftPressed: step(-0.05)
            Keys.onDownPressed: step(-0.05)
            Keys.onRightPressed: step(0.05)
            Keys.onUpPressed: step(0.05)
            Keys.onEscapePressed: root.done()
            Keys.onReturnPressed: root.done()
            // A drag sends one step a frame, the newest.
            Timer { id: sending; interval: 16; onTriggered: root.call({ volume: Math.round(volume.value * 100) / 100 }) }
        }
        Row {
            id: buttons
            anchors { right: parent.right; rightMargin: pill.pad; verticalCenter: parent.verticalCenter }
            Controls.ToolButton {
                id: mute
                icon.name: root.muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic"
                text: root.muted ? "Unmute music" : "Mute music"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered && !pressed
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.call({ muted: !root.muted })
                onPressAndHold: volume.forceActiveFocus(Qt.MouseFocusReason)
            }
            Controls.ToolButton {
                id: bars
                text: root.playing ? "Pause music" : "Play music"
                display: Controls.AbstractButton.IconOnly
                width: mute.width
                height: mute.height
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered && !pressed
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.toggle()
                contentItem: Item {
                    id: eq
                    // Seven steps a second, only while it plays and can be seen, and not at all with animations turned off.
                    property int step: 0
                    readonly property var steps: [[7, 12, 9, 5], [11, 8, 13, 9], [6, 13, 7, 12], [13, 6, 10, 7], [9, 11, 5, 13], [5, 9, 12, 8]]
                    readonly property bool moving: root.playing && root.visible && Kirigami.Units.longDuration > 1 && Window.visibility !== Window.Minimized && Window.visibility !== Window.Hidden
                    Timer { interval: 140; repeat: true; running: eq.moving; onTriggered: eq.step = (eq.step + 1) % eq.steps.length }
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            readonly property real unit: Kirigami.Units.iconSizes.small / 16
                            width: Math.max(2, Math.round(2 * unit))
                            height: Math.round((root.playing ? eq.steps[eq.step][index] : 3) * unit)
                            x: Math.round(eq.width / 2 - 7 * unit + index * 4 * unit)
                            y: Math.round(eq.height / 2 + 7 * unit) - height
                            radius: width / 2
                            color: Kirigami.Theme.textColor
                        }
                    }
                }
            }
        }
    }
}
