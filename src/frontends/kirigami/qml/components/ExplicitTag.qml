import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "E" mark for explicit content, in a list row (on a cover use AlbumCell's own badge).
Rectangle {
    implicitWidth: Kirigami.Units.iconSizes.small
    implicitHeight: Kirigami.Units.iconSizes.small
    radius: Kirigami.Units.cornerRadius
    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.16)
    Controls.Label {
        anchors.centerIn: parent
        text: "E"
        font.pointSize: Ui.smallFont.pointSize - 1
        font.weight: Font.Bold
        color: Kirigami.Theme.disabledTextColor
    }
    Accessible.role: Accessible.StaticText
    Accessible.name: "Explicit"
}
