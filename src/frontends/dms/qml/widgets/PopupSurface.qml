import QtQuick
import QtQuick.Effects
import Loom

// Container of a popup that opens over the player bar or the page: one tone above the bar
// (surfaceContainerHighest) with the M3 level-2 shadow, so its edge reads in dark too.
Item {
    id: root
    property real radius: Theme.radius("l")
    RectangularShadow {
        anchors.fill: surface
        radius: root.radius
        offset.y: 2
        blur: 10
        spread: 1
        color: Theme.withAlpha(Theme.shadow, Theme.isLight ? 0.22 : 0.6)
    }
    Rectangle {
        id: surface
        anchors.fill: parent
        radius: root.radius
        color: Theme.surfaceContainerHighest
        border.width: 1
        border.color: Theme.withAlpha(Theme.outlineVariant, Theme.isLight ? 0.5 : 0.8)
    }
}
