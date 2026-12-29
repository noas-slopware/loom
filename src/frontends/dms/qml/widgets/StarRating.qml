import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's album rating: five stars in half steps, `value` 0..10 (-1 or 0 = no rating). Hover shows
// what a click would set; a click on the star that is already the rating clears it. rated(stars)
// asks for the change (stars 0 = clear): the caller sends albumRating and `value` follows the answer.
Item {
    id: root
    property int value: -1
    property bool editable: true
    property real starSize: 22
    // Someone else's stars (an album's editorial rating): grey instead of the accent.
    property bool muted: false
    signal rated(int stars)
    readonly property int shown: hoverHalf > 0 ? hoverHalf : Math.max(0, value)
    property int hoverHalf: 0
    implicitWidth: starSize * 5 + 4 * 2
    implicitHeight: starSize
    Accessible.role: Accessible.Slider
    Accessible.name: "Rating"
    Accessible.description: value > 0 ? (value / 2) + " of 5 stars" : "Not rated"

    Row {
        spacing: 2
        Repeater {
            model: 5
            delegate: Item {
                id: star
                required property int index
                width: root.starSize; height: root.starSize
                readonly property int full: (index + 1) * 2
                DIcon {
                    anchors.fill: parent
                    size: root.starSize
                    name: root.shown >= star.full ? "star" : root.shown === star.full - 1 ? "star_half" : "star"
                    filled: root.shown >= star.full - 1
                    color: root.shown >= star.full - 1 ? (root.hoverHalf > 0 ? Style.primary : root.muted ? Style.outline : Style.tertiary) : Style.outlineVariant
                }
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        enabled: root.editable
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        function halfAt(x) {
            const cell = root.starSize + 2;
            const i = Math.min(4, Math.max(0, Math.floor(x / cell)));
            return i * 2 + ((x - i * cell) < root.starSize / 2 ? 1 : 2);
        }
        onPositionChanged: mouse => root.hoverHalf = halfAt(mouse.x)
        onExited: root.hoverHalf = 0
        onClicked: mouse => {
            const h = halfAt(mouse.x);
            root.rated(h === root.value ? 0 : h);
        }
    }
}
