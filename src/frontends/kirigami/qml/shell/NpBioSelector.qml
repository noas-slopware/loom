import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's menu_performer_bio_selector: the performers of the playing track that have a biography
// (Roon.nowPlayingBio.performers), the one on show marked. A pick is `nowPlayingBioIndex {index}`; the
// Bio page (Roon.nowPlayingArtist) follows it.
SheetMenu {
    id: root
    readonly property var bio: Roon.nowPlayingBio || ({})
    readonly property var performers: bio.performers || []
    readonly property int current: Number(bio.index) || 0

    Instantiator {
        model: root.performers
        delegate: Controls.MenuItem {
            required property var modelData
            required property int index
            text: modelData.name || ""
            checkable: true
            checked: index === root.current
            autoExclusive: true
            onTriggered: Roon.muse("nowPlayingBioIndex", { index: index })
        }
        onObjectAdded: (i, o) => root.insertItem(i, o)
        onObjectRemoved: (i, o) => root.removeItem(o)
    }
}
