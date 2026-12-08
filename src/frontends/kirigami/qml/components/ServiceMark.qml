import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// The mark Roon puts on a streaming service's page title and items (TIDAL: three diamonds in a
// row and one under the middle one). Drawn, so it takes any colour. Other services show no mark.
Item {
    id: root
    property string service: "tidal"
    property real size: Kirigami.Units.gridUnit
    property color color: Kirigami.Theme.textColor
    readonly property real cell: size / 3

    visible: service === "tidal"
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
