import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// Cover art from the Core, rounded (Kirigami.ShadowedImage), with an icon placeholder while it
// loads or when there is none. round = a circle (artists use PersonAvatar for initials).
Item {
    id: root
    property string imageKey
    property int requestSize: 300
    property string aspect: "1by1"
    property bool round: false
    property real radius: Kirigami.Units.cornerRadius
    property string fallbackIcon: "media-optical-audio"
    property bool shadow: false
    property real maxIcon: Kirigami.Units.iconSizes.large
    readonly property int status: img.status

    implicitWidth: Kirigami.Units.gridUnit * 4
    implicitHeight: implicitWidth

    Kirigami.ShadowedImage {
        id: img
        anchors.fill: parent
        source: {
            Roon.artBase;   // artUrl() builds on it: a cover shown before the daemon answered, or across its restart, asks again
            if (root.imageKey.startsWith("data:"))   // a picture sent along with the page (Year On Record)
                return root.imageKey;
            return root.imageKey !== "" ? Roon.artUrl(root.imageKey, root.requestSize, root.aspect) : "";
        }
        sourceSize: root.aspect === "1by1" ? Qt.size(root.requestSize, root.requestSize) : Qt.size(root.requestSize, 0)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        mipmap: true
        radius: root.round ? Math.min(width, height) / 2 : root.radius
        color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08)
        shadow.size: root.shadow ? Kirigami.Units.gridUnit : 0
        shadow.yOffset: root.shadow ? Kirigami.Units.smallSpacing : 0
        shadow.color: Qt.rgba(0, 0, 0, 0.28)
    }
    // The placeholder only exists until the art is there (a covers grid keeps hundreds of these).
    Loader {
        anchors.centerIn: parent
        width: Math.min(root.maxIcon, parent.width / 2)
        height: width
        active: img.status !== Image.Ready
        sourceComponent: Kirigami.Icon {
            source: root.fallbackIcon
            opacity: 0.4
        }
    }
}
