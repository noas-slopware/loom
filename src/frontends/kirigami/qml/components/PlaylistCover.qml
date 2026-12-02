import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// A playlist's cover as Roon draws it (componentlibrary.broo:35121-35174): the custom cover when it has one, else four quarter
// covers (the first four images) when the row says `collage`, else the one image. `images` is the row's image keys.
Item {
    id: root
    property string imageKey: ""
    property var images: []
    property bool collage: false
    property bool smart: false
    property int requestSize: 160
    readonly property real half: Math.floor(width / 2)

    implicitWidth: Kirigami.Units.iconSizes.huge
    implicitHeight: implicitWidth

    CoverImage {
        anchors.fill: parent
        visible: !root.collage
        imageKey: root.imageKey
        requestSize: root.requestSize
        fallbackIcon: root.smart ? "tools-wizard" : "view-media-playlist"
    }
    Grid {
        anchors.fill: parent
        visible: root.collage
        columns: 2
        Repeater {
            model: 4
            delegate: CoverImage {
                required property int index
                width: root.half
                height: root.half
                radius: 0
                imageKey: (root.images || [])[index] || ""
                requestSize: Math.max(60, root.requestSize / 2)
                fallbackIcon: "media-optical-audio"
            }
        }
    }
}
