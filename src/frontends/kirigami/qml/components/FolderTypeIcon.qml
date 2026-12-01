import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// The icon of a playlist folder by its type, as Roon draws it (desktopplaylistbrowser.broo:148-217, the `folder_type` map in
// the playlist_folder card): Tidal, Qobuz, KKBox, Imported (files), iTunes, and the plain folder for everything else
// (loomd's folderType: Custom 0, Profile 1, Shared 2, Imported 3, ITunes 4, Tidal 5, Qobuz 6, KKBox 7).
// Tidal is the service mark; the others are Breeze place icons.
Item {
    id: root
    property int folderType: 0
    property real size: Kirigami.Units.iconSizes.medium
    readonly property string iconName: folderType === 6 ? "folder-cloud"
        : folderType === 7 ? "folder-remote"
        : folderType === 3 ? "folder-download"
        : folderType === 4 ? "folder-music"
        : "folder"
    implicitWidth: size
    implicitHeight: size
    ServiceMark {
        anchors.centerIn: parent
        visible: root.folderType === 5
        size: root.size * 0.9
    }
    Kirigami.Icon {
        anchors.fill: parent
        visible: root.folderType !== 5
        source: root.iconName
    }
}
