import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as KirigamiComponents
import LoomKirigami

// A person (artist, composer, profile) as a circle: their photo, or Roon's initials on a colour
// picked from the name (Kirigami Addons' Avatar colours). Initials follow Roon's rule (Ui.initials:
// "C.H.I.N.O." -> CO, シャロ -> シロ), which Avatar's own rule doesn't.
Item {
    id: root
    property string name
    property string imageKey
    property int requestSize: 300
    property string fallbackIcon: "user"
    readonly property string initials: Ui.initials(name)
    readonly property color tint: KirigamiComponents.NameUtils.colorsFromString(name)
    readonly property int status: img.status
    readonly property bool hasImage: img.status === Image.Ready

    implicitWidth: Kirigami.Units.gridUnit * 4
    implicitHeight: implicitWidth

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        visible: !root.hasImage
        color: root.name !== "" ? root.tint : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
        Controls.Label {
            anchors.centerIn: parent
            visible: root.initials !== ""
            text: root.initials
            font.pixelSize: Math.max(8, parent.width * 0.36)
            font.weight: Font.DemiBold
            color: Kirigami.ColorUtils.brightnessForColor(root.tint) === Kirigami.ColorUtils.Light ? "black" : "white"
        }
        Kirigami.Icon {
            anchors.centerIn: parent
            visible: root.initials === ""
            width: parent.width * 0.5
            height: width
            source: root.fallbackIcon
            color: root.name !== "" ? (Kirigami.ColorUtils.brightnessForColor(root.tint) === Kirigami.ColorUtils.Light ? "black" : "white") : Kirigami.Theme.textColor
        }
    }
    Kirigami.ShadowedImage {
        id: img
        anchors.fill: parent
        visible: root.hasImage
        source: {
            Roon.artBase;   // as in CoverImage
            if (root.imageKey.startsWith("data:"))
                return root.imageKey;
            return root.imageKey !== "" ? Roon.artUrl(root.imageKey, root.requestSize, "1by1") : "";
        }
        sourceSize: Qt.size(root.requestSize, root.requestSize)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        mipmap: true
        radius: width / 2
    }
}
