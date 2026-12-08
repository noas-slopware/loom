import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// The page heart (album, artist, composition): outline when it isn't a favourite, filled and red
// when it is. The page owns the state (`on` follows what the Core says); a click only asks (clicked).
Controls.ToolButton {
    id: root
    property bool on: false
    property bool onDark: false      // over a photo: white outline
    readonly property color restColor: onDark ? "white" : Kirigami.Theme.textColor

    icon.name: on ? "emblem-favorite" : "emblem-favorite-symbolic"
    icon.color: on ? Kirigami.Theme.negativeTextColor : restColor
    text: on ? "Remove from favorites" : "Add to favorites"
    display: Controls.AbstractButton.IconOnly
    checked: on
    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
    Controls.ToolTip.text: text
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
}
