import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A shelf with its own tabs under the heading (Roon's "More from my library": Singles & EPs |
// Appearances | Compilations; "Recommended albums": Albums | Latest): the heading with ‹ › and an
// optional button, PageTabs, then the albums of the chosen tab. tabs: [{ id, label, albums }].
ColumnLayout {
    id: root
    property string title
    property var tabs: []
    property string currentId: ""
    property string buttonText: ""
    property real itemWidth: Kirigami.Units.gridUnit * 10
    property var dismissLists: ({})        // tab id -> the Core's recommendation list key ("Dismiss from this list")
    signal button

    readonly property var shownTabs: (tabs || []).filter(t => (t.albums || []).length > 0)
    readonly property var current: shownTabs.find(t => t.id === currentId) || shownTabs[0] || ({ albums: [] })

    visible: shownTabs.length > 0
    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 2
            text: root.title
            elide: Text.ElideRight
        }
        Controls.ToolButton {
            visible: list.contentWidth > list.width + 1
            enabled: !list.atXBeginning
            icon.name: "go-previous"
            text: "Previous"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(-1)
        }
        Controls.ToolButton {
            visible: list.contentWidth > list.width + 1
            enabled: !list.atXEnd
            icon.name: "go-next"
            text: "Next"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(1)
        }
        Controls.ToolButton {
            visible: root.buttonText !== ""
            text: root.buttonText
            onClicked: root.button()
        }
    }
    PageTabs {
        Layout.fillWidth: true
        visible: root.shownTabs.length > 1
        tabs: root.shownTabs
        currentId: root.current.id || ""
        onSelected: id => root.currentId = id
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: root.itemWidth + Kirigami.Units.gridUnit * 4.5
        orientation: ListView.Horizontal
        spacing: Kirigami.Units.largeSpacing
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.current.albums || []
        function page(dir) {
            anim.stop();
            anim.from = contentX;
            anim.to = Math.max(originX, Math.min(originX + contentWidth - width, contentX + dir * Math.max(root.itemWidth, width - root.itemWidth)));
            anim.start();
        }
        NumberAnimation { id: anim; target: list; property: "contentX"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
        delegate: AlbumCell {
            required property var modelData
            width: root.itemWidth
            height: ListView.view.height
            imageKey: modelData.image || ""
            title: modelData.title || ""
            subtitle: modelData.artist || ""
            detail: modelData.format || ""
            overline: modelData.overline || ""
            compilation: !!modelData.compilation
            rating: modelData.rating === undefined ? -1 : modelData.rating
            ratingMine: modelData.ratingMine !== false
            isPick: !!modelData.isPick
            playable: true
            menuKind: "album"
            menuOid: modelData.oid || ""
            menuKey: modelData.key
            menuDismiss: root.dismissLists[root.current.id] || ""
            onClicked: Router.go("album", modelData.key, modelData.openFrom)
            onPlayClicked: Roon.playAlbum(modelData.key, "now")
        }
    }
}
