import QtQuick
import Loom

// Wheel and touchpad scrolling the way Dux Modular Shell does it (DCommon's
// DFlickable + WheelInput.js + ScrollConstants.js, MIT): 60 px per wheel notch,
// high-res wheels and touchpads scaled by 3.5, touchpad flings keep momentum with
// friction 0.96. Declare inside any Flickable/ListView/GridView. The momentum
// animation runs only while a fling is coasting.
WheelHandler {
    id: root
    // Declared inside a Flickable, a handler lands on its contentItem; step up to the view.
    readonly property var flick: parent && parent.contentY !== undefined ? parent : parent ? parent.parent : null
    property real wheelStep: 60
    property real touchpadSpeed: 3.5
    property real friction: 0.96
    property real velocity: 0
    property real momentum: 0
    property real lastTime: 0
    property var samples: []
    property bool usedWheel: false

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    // Horizontal-only views (carousels) keep Qt's own handling.
    enabled: flick && flick.flickableDirection !== Flickable.HorizontalFlick

    function clampY(y) {
        const min = flick.originY;
        const max = flick.originY + Math.max(0, flick.contentHeight - flick.height);
        return Math.max(min, Math.min(max, y));
    }
    function moveBy(dy) {
        if (flick.flicking)
            flick.cancelFlick();
        flick.contentY = clampY(flick.contentY + dy);
    }
    function stop() {
        coast.running = false;
        velocity = 0;
        momentum = 0;
        samples = [];
    }

    onWheel: event => {
        const now = Date.now();
        const dt = now - lastTime;
        lastTime = now;
        const touchpad = event.phase !== Qt.NoScrollPhase && (event.pixelDelta.x !== 0 || event.pixelDelta.y !== 0);
        const angle = event.angleDelta.y;
        if (!touchpad && angle === 0) {
            event.accepted = false;
            return;
        }
        if (!touchpad) {
            usedWheel = true;
            stop();
            if (angle % 120 === 0)
                moveBy((angle > 0 ? -1 : 1) * Math.round(Math.abs(angle) / 120) * wheelStep);
            else
                moveBy(-angle / 8 * touchpadSpeed);
        } else {
            usedWheel = false;
            coast.running = false;
            let delta = event.pixelDelta.y * touchpadSpeed;
            samples.push({ delta: delta, time: now });
            samples = samples.filter(s => now - s.time < 100);
            if (samples.length > 1) {
                const total = samples.reduce((sum, s) => sum + s.delta, 0);
                const span = now - samples[0].time;
                if (span > 0)
                    velocity = Math.max(-2500, Math.min(2500, total / span * 1000));
            }
            if (dt < 50) {
                momentum = momentum * 0.92 + delta * 0.15;
                delta += momentum;
            } else {
                momentum = 0;
            }
            moveBy(-delta);
        }
        event.accepted = true;
    }
    onActiveChanged: {
        if (active)
            return;
        // Fingers lifted: coast if the touchpad was moving fast enough.
        if (!usedWheel && Math.abs(velocity) >= 50 && flick.visible)
            coast.running = true;
        else
            stop();
    }

    property FrameAnimation coast: FrameAnimation {
        running: false
        onTriggered: {
            const y = root.flick.contentY - root.velocity * frameTime;
            const clamped = root.clampY(y);
            root.flick.contentY = clamped;
            root.velocity *= Math.pow(root.friction, frameTime / 0.016);
            if (clamped !== y || Math.abs(root.velocity) < 5)
                root.stop();
        }
    }
}
