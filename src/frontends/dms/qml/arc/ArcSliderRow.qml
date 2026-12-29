import QtQuick
import Loom
import qs.DCommon.Common

// A settings row for a number: its name and value over a slider. The value goes out once, on release.
ListRow {
    id: root
    property string label
    property real from: 0
    property real to: 1
    property real stepSize: 0
    property real value: 0
    property var format: v => String(v)
    signal committed(real v)
    function snap(v) {
        if (stepSize > 0)
            v = from + Math.round((v - from) / stepSize) * stepSize;
        return Math.max(from, Math.min(to, Math.round(v * 10000) / 10000));
    }
    interactive: false
    width: parent ? parent.width : 0
    height: visible ? col.implicitHeight + Style.spacingM * 2 : 0
    Column {
        id: col
        width: parent.width
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingXS
        Row {
            width: parent.width
            LineText { width: parent.width - number.width; text: root.label; font.pixelSize: Style.fontSizeLarge; wrapMode: Text.WordWrap }
            LineText { id: number; text: root.format(slider.dragging ? root.snap(slider.shownValue) : root.value); color: Style.onSurfaceVariant }
        }
        LoomSlider {
            id: slider
            width: parent.width
            from: root.from
            to: root.to
            value: root.value
            live: false
            showStops: false
            Accessible.name: root.label
            onReleased: v => root.committed(root.snap(v))
        }
    }
}
