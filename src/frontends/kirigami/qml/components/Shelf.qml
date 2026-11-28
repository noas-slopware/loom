import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A Roon shelf: section header (Heading + ‹ › + MORE) over a horizontal list.
// model / delegate as for a ListView (delegate width = itemWidth); showMore adds the MORE
// button (more() signal). Hidden when the model is empty unless keepWhenEmpty. `headerExtra`
// items (e.g. a PageTabs or a SortButton) can be put in the header row via the default
// property `extra`.
ColumnLayout {
    id: root
    property string title
    property alias model: list.model
    property alias delegate: list.delegate
    property alias list: list
    property real itemWidth: Kirigami.Units.gridUnit * 10
    property real itemHeight: itemWidth + Kirigami.Units.gridUnit * 4
    property bool showMore: false
    property string moreText: "More"
    property bool keepWhenEmpty: false
    property bool showArrows: true            // ‹ › in the header (a phone swipes instead)
    default property alias extra: extraRow.data
    readonly property int count: list.count
    signal more

    visible: keepWhenEmpty || list.count > 0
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
        RowLayout {
            id: extraRow
            spacing: Kirigami.Units.smallSpacing
        }
        Controls.ToolButton {
            visible: root.showArrows && list.contentWidth > list.width + 1
            enabled: !list.atXBeginning
            icon.name: "go-previous"
            text: "Previous"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(-1)
        }
        Controls.ToolButton {
            visible: root.showArrows && list.contentWidth > list.width + 1
            enabled: !list.atXEnd
            icon.name: "go-next"
            text: "Next"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(1)
        }
        Controls.ToolButton {
            visible: root.showMore
            text: root.moreText
            onClicked: root.more()
        }
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.preferredHeight: root.itemHeight
        orientation: ListView.Horizontal
        spacing: Kirigami.Units.largeSpacing
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: width
        function page(dir) {
            anim.stop();
            anim.from = contentX;
            anim.to = Math.max(originX, Math.min(originX + contentWidth - width, contentX + dir * Math.max(root.itemWidth, width - root.itemWidth)));
            anim.start();
        }
        NumberAnimation { id: anim; target: list; property: "contentX"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
    }
}
