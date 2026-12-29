import QtQuick
import qs.DCommon.Widgets

// The library's DSlider for any range: it counts whole steps only, so from..to is laid on `steps` of them. The value stays
// the caller's: a drag or a key asks with moved() and released(), and the handle follows the caller again afterwards.
Item {
    id: root
    property real from: 0
    property real to: 100
    property real value: 0
    property real step: 0               // 0: as fine as the slider goes
    property bool live: true
    property alias size: slider.size
    property alias showStops: slider.showStops
    property alias fillColor: slider.fillColor
    property alias trackColor: slider.trackColor
    property alias trackHeight: slider.trackHeight
    property alias handleHeight: slider.handleHeight
    readonly property alias dragging: slider.isDragging
    readonly property int steps: step > 0 ? Math.max(1, Math.round((to - from) / step)) : 1000
    readonly property real shownValue: dragging ? valueOf(slider.value) : value
    signal moved(real value)
    signal released(real value)

    function valueOf(i) { return from + (to - from) * i / steps; }
    function stepOf(v) { return to > from ? Math.round(Math.max(0, Math.min(1, (v - from) / (to - from))) * steps) : 0; }

    implicitWidth: 200
    implicitHeight: slider.height

    DSlider {
        id: slider
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        minimum: 0
        maximum: root.steps
        wheelStep: Math.max(1, Math.round(root.steps / 50))
        showValue: false                // the callers write it beside the slider, in its own unit
        usePopupTransparency: false
        Accessible.name: root.Accessible.name
        onSliderValueChanged: v => { if (root.live) root.moved(root.valueOf(v)); }
        onSliderDragFinished: v => { root.released(root.valueOf(v)); follow(); }
        function follow() { if (!isDragging) value = Qt.binding(() => root.stepOf(root.value)); }
        onIsDraggingChanged: follow()
        Component.onCompleted: follow()
    }
}
