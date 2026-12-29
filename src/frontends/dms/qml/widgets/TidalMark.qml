import QtQuick
import Loom
import qs.DCommon.Common

// The TIDAL mark Roon puts on TIDAL items and page titles: three diamonds in a row and
// one under the middle one. Drawn, not an image, so it takes any color.
Item {
    id: root
    property real size: 16          // width; the mark is 2/3 as tall
    property color color: Style.onSurface
    readonly property real cell: size / 3
    implicitWidth: size
    implicitHeight: cell * 2
    Repeater {
        model: [[0.5, 0.5], [1.5, 0.5], [2.5, 0.5], [1.5, 1.5]]
        delegate: Rectangle {
            required property var modelData
            width: root.cell * 0.68
            height: width
            x: modelData[0] * root.cell - width / 2
            y: modelData[1] * root.cell - height / 2
            rotation: 45
            antialiasing: true
            color: root.color
        }
    }
}
