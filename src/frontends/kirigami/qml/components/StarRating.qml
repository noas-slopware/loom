import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's rating: five stars in half steps, value 0..10 (0 = no rating). Click the left half of a
// star for a half, the right half for a whole one; clicking the rating you already have clears it.
// rated(stars) carries 0 for "clear".
Row {
    id: root
    property int value: 0
    property bool readOnly: false
    property int hovered: 0
    property real starSize: Kirigami.Units.iconSizes.smallMedium
    property color emptyColor: Kirigami.Theme.disabledTextColor
    property color fillColor: Kirigami.Theme.neutralTextColor
    signal rated(int stars)

    spacing: 0
    Repeater {
        model: 5
        delegate: Item {
            id: star
            required property int index
            readonly property int shown: root.hovered > 0 ? root.hovered : root.value
            readonly property real fill: Math.max(0, Math.min(1, (star.shown - star.index * 2) / 2))
            width: root.starSize
            height: width
            Kirigami.Icon {
                anchors.fill: parent
                source: "non-starred-symbolic"
                color: root.emptyColor
            }
            Item {
                width: parent.width * star.fill
                height: parent.height
                clip: true
                Kirigami.Icon {
                    width: star.width
                    height: star.height
                    source: "starred-symbolic"
                    color: root.fillColor
                }
            }
            MouseArea {
                anchors.fill: parent
                enabled: !root.readOnly
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                function stars(mx) { return star.index * 2 + (mx < width / 2 ? 1 : 2); }
                onPositionChanged: mouse => root.hovered = stars(mouse.x)
                onExited: root.hovered = 0
                onClicked: mouse => {
                    const n = stars(mouse.x);
                    root.rated(n === root.value ? 0 : n);
                }
            }
        }
    }
    Accessible.role: Accessible.Slider
    Accessible.name: "Rating " + (root.value / 2) + " of 5"
}
