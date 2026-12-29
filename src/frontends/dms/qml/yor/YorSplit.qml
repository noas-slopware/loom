import QtQuick
import Loom

// A page in two parts: the words and the picture. Side by side where there is room, one under the other on a phone and a card.
Item {
    id: root
    property var k
    default property alias lead: leadCol.data
    property alias art: artCol.data
    property real ratio: 0.45
    property real gap: k.s(k.pick(64, 24))
    property real leadSpacing: k.s(k.pick(18, 12))
    property real artSpacing: k.s(k.pick(24, 18))
    // Without a picture the words have the whole page.
    readonly property bool bare: artCol.height <= 0
    readonly property real leadW: k.tall || bare ? width : (width - gap) * ratio
    readonly property real artW: k.tall ? width : (width - gap) * (1 - ratio)
    // How tall the picture may be.
    readonly property real artH: k.tall ? Math.max(width * 0.62, k.roomH - leadCol.height - gap) : k.roomH
    width: k.roomW
    implicitHeight: k.tall ? leadCol.height + (artCol.height > 0 ? gap + artCol.height : 0) : Math.max(leadCol.height, artCol.height)
    height: implicitHeight
    Column {
        id: leadCol
        width: root.leadW
        spacing: root.leadSpacing
        // Beside a picture that is longer than the page the words stay in the middle of the first screenful.
        y: root.k.tall ? 0 : Math.max(0, (Math.min(root.height, root.k.roomH) - height) / 2)
    }
    Column {
        id: artCol
        width: root.artW
        spacing: root.artSpacing
        x: root.k.tall ? 0 : root.width - width
        y: root.k.tall ? leadCol.height + root.gap : Math.max(0, (Math.min(root.height, root.k.roomH) - height) / 2)
    }
}
